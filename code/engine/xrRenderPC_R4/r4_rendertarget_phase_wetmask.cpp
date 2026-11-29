#include "stdafx.h"
#include "r4_rendertarget.h"
#include "../xrEngine/IGame_Level.h"
#include "../xrEngine/IGame_Persistent.h"
#include "../xrEngine/Environment.h"

// The wet mask (IGame_Level::WetMask, from level.wetmask): ground that turns into a thin film of water as the
// level gets wet. No geometry: one full-screen pass at the start of the forward phase, before the level's forward
// geometry (water, glass), which is then drawn over it with the depth test. For every pixel it finds the point
// of the level under it, reads the mask there, and blends wet ground over the frame: darker or muddy, with the
// sky and the screen reflected in it the way the rain puddles reflect them.
// A rain puddle standing on marked ground is drawn over the film; where its water is shallow and clear, the film
// shows through it.

bool CRender::WetMaskEnabled() const { return !!ps_r2_ls_flags_ext.test(R4FLAGEXT_WET_MASK); }

// The frame as it is now, for what the rain puddles and the wet ground reflect: the forward pass draws into the
// frame, so they read a copy. Each of the two makes its own, on every view that is drawn (a frame can hold more
// than one: the scope lens).
void CRenderTarget::puddles_copy_frame() {
    if (RImplementation.o.dx10_msaa)
        HW.pContext->ResolveSubresource(rt_PuddlesImage->pTexture->surface_get(), 0,
                                        rt_Generic_0_r->pTexture->surface_get(), 0, DXGI_FORMAT_R8G8B8A8_UNORM);
    else
        HW.pContext->CopyResource(rt_PuddlesImage->pTexture->surface_get(), rt_Generic_0->pTexture->surface_get());
}

void CRenderTarget::wetmask_destroy() {
    if (t_wetmask)
        t_wetmask->surface_set(nullptr);
    if (t_wetmask_height)
        t_wetmask_height->surface_set(nullptr);
    _RELEASE(t_wetmask_surf);
    _RELEASE(t_wetmask_height_surf);
    m_wetmask_ready = false;
}

// The level's mask as two textures: the three channels, and the height of the painted ground.
void CRenderTarget::wetmask_create() {
    wetmask_destroy();
    if (!g_pGameLevel || !g_pGameLevel->WetMask.Valid())
        return;
    CLevelWetMask& Mask = g_pGameLevel->WetMask;
    // (a render target made while the level is up, after a device reset: the pixels were given up, read again)
    if (Mask.GetPixels().empty())
        Mask.Load();
    if (!Mask.Valid() || Mask.GetPixels().empty() || Mask.GetHeights().empty())
        return;
    const SWetMaskHeader& Header = Mask.GetHeader();

    // reflectivity, rate, muddiness; three bytes a pixel in the file, four in the texture
    xr_vector<u8> Texels(size_t(Header.width) * Header.height * 4);
    {
        const u8* Source = Mask.GetPixels().data();
        u8* Target = Texels.data();
        for (size_t Pixel = 0, Count = size_t(Header.width) * Header.height; Pixel < Count; ++Pixel, Source += 3, Target += 4) {
            Target[0] = Source[0];
            Target[1] = Source[1];
            Target[2] = Source[2];
            Target[3] = 255;
        }
    }

    D3D11_TEXTURE2D_DESC Desc = {};
    Desc.Width = Header.width;
    Desc.Height = Header.height;
    Desc.MipLevels = 1;
    Desc.ArraySize = 1;
    Desc.SampleDesc.Count = 1;
    Desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    Desc.Usage = D3D11_USAGE_IMMUTABLE;
    Desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA Data = {};
    Data.pSysMem = Texels.data();
    Data.SysMemPitch = Header.width * 4;
    if (FAILED(HW.pDevice->CreateTexture2D(&Desc, &Data, &t_wetmask_surf))) {
        Msg("! level.wetmask: can't create the %u x %u mask texture, wet ground is off", Header.width, Header.height);
        wetmask_destroy();
        return;
    }

    Desc.Width = Header.height_width;
    Desc.Height = Header.height_height;
    Desc.Format = DXGI_FORMAT_R16_UNORM;
    Data.pSysMem = Mask.GetHeights().data();
    Data.SysMemPitch = Header.height_width * sizeof(u16);
    if (FAILED(HW.pDevice->CreateTexture2D(&Desc, &Data, &t_wetmask_height_surf))) {
        Msg("! level.wetmask: can't create the %u x %u height texture, wet ground is off", Header.height_width,
            Header.height_height);
        wetmask_destroy();
        return;
    }

    t_wetmask->surface_set(t_wetmask_surf);
    t_wetmask_height->surface_set(t_wetmask_height_surf);
    m_wetmask_ready = true;
    // the textures have them now: tens of megabytes for a level's mask
    Mask.ReleasePixels();
}

void CRenderTarget::phase_wetmask() {
    if (!m_wetmask_ready)
        return;
    const float Wetness = g_pGamePersistent->Environment().wetness_factor;
    if (Wetness <= 0.f)
        return;

    PIX_EVENT(phase_wetmask);
    puddles_copy_frame();

    const SWetMaskHeader& Header = g_pGameLevel->WetMask.GetHeader();

    // A quad over the screen (the vertex shader takes pixels)
    u32 Offset = 0;
    const float W = float(Device.dwWidth), H = float(Device.dwHeight);
    const u32 Color = color_rgba(255, 255, 255, 255);
    FVF::TL* Vertices = (FVF::TL*)RCache.Vertex.Lock(4, g_combine->vb_stride, Offset);
    Vertices->set(-0.5f, H - 0.5f, EPS_S, 1.f, Color, 0.f, 1.f);
    Vertices++;
    Vertices->set(-0.5f, -0.5f, EPS_S, 1.f, Color, 0.f, 0.f);
    Vertices++;
    Vertices->set(W - 0.5f, H - 0.5f, EPS_S, 1.f, Color, 1.f, 1.f);
    Vertices++;
    Vertices->set(W - 0.5f, -0.5f, EPS_S, 1.f, Color, 1.f, 0.f);
    Vertices++;
    RCache.Vertex.Unlock(4, g_combine->vb_stride);

    Fmatrix ViewToWorld;
    ViewToWorld.invert(Device.mView);

    RCache.set_xform_world(Fidentity);
    RCache.set_Shader(s_wetmask);
    RCache.set_c("m_wetmask_v2w", ViewToWorld);
    // the mask's box: where it starts, and one over its size
    RCache.set_c("wetmask_box", Header.min_x, Header.min_z, 1.f / (Header.max_x - Header.min_x),
                 1.f / (Header.max_z - Header.min_z));
    // the heights: what a texel of 0 and of 65534 stand for, and the cells each way
    RCache.set_c("wetmask_height", Header.height_min, (Header.height_max - Header.height_min) * (65535.f / 65534.f),
                 float(Header.height_width), float(Header.height_height));
    RCache.set_c("wetmask_params", Wetness, ps_r2_ls_flags_ext.test(R4FLAGEXT_PUDDLES_SSR) ? 1.f : 0.f, 0.f, 0.f);
    RCache.set_c("wetmask_mud", float(color_get_R(Header.mud_color)) / 255.f, float(color_get_G(Header.mud_color)) / 255.f,
                 float(color_get_B(Header.mud_color)) / 255.f, 0.f);
    RCache.set_Geometry(g_combine);
    RCache.set_CullMode(CULL_NONE);
    // not the sky: the geometry pass marks what it draws
    RCache.set_Stencil(TRUE, D3DCMP_LESSEQUAL, 0x01, 0xff, 0x00);
    RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);
    RCache.set_Stencil(FALSE);
    RCache.set_CullMode(CULL_CCW);
}
