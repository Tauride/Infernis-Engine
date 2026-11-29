#include "stdafx.h"
#include "r4_rendertarget.h"
#include "../xrEngine/IGame_Level.h"
#include "../xrEngine/IGame_Persistent.h"
#include "../xrEngine/Environment.h"

// Rain puddles (IGame_Level::Puddles, from level.puddles): one level water quad per puddle, standing at
// wetness * max_height above the puddle's position. Drawn in the forward pass, right after the level's water.

bool CRender::PuddlesEnabled() const { return !!ps_r2_ls_flags_ext.test(R4FLAGEXT_PUDDLES); }

void CRenderTarget::phase_puddles() {
    const auto& Surfaces = g_pGameLevel->Puddles.GetSurfaces();
    const float Wetness = g_pGamePersistent->Environment().wetness_factor;
    if (Surfaces.empty() || Wetness <= 0.f)
        return;

    PIX_EVENT(phase_puddles);

    // The puddles in view, as quads in world space
    static const Fvector2 Corners[4] = {{-1.f, -1.f}, {-1.f, 1.f}, {1.f, -1.f}, {1.f, 1.f}};
    xr_vector<Fvector>& Points = m_puddle_points;
    Points.clear();
    for (const CLevelPuddles::Surface& Puddle : Surfaces) {
        const float Height = Wetness * Puddle.MaxHeight;
        Fvector Center;
        Center.mad(Puddle.World.c, Puddle.World.j, Height);
        if (!RImplementation.ViewBase.testSphere_dirty(Center, Puddle.Radius))
            continue;

        for (const Fvector2& Corner : Corners) {
            Fvector Point;
            Puddle.World.transform_tiny(Point, Fvector().set(Corner.x, Height, Corner.y));
            Points.push_back(Point);
        }
    }
    if (Points.empty())
        return;

    // Their reflections read the frame as it is now: the forward pass draws into it, so they get a copy.
    const bool Reflections = !!ps_r2_ls_flags_ext.test(R4FLAGEXT_PUDDLES_SSR);
    if (Reflections) {
        if (RImplementation.o.dx10_msaa)
            HW.pContext->ResolveSubresource(rt_PuddlesImage->pTexture->surface_get(), 0,
                                            rt_Generic_0_r->pTexture->surface_get(), 0,
                                            DXGI_FORMAT_R8G8B8A8_UNORM);
        else
            HW.pContext->CopyResource(rt_PuddlesImage->pTexture->surface_get(),
                                      rt_Generic_0->pTexture->surface_get());
    }

    RCache.set_xform_world(Fidentity);
    RCache.set_Shader(s_puddles);
    RCache.set_c("puddle_params", Reflections ? 1.f : 0.f, Wetness, 0.f, 0.f);
    RCache.set_Geometry(g_puddles);
    RCache.set_CullMode(CULL_NONE);

    // A batch at a time through the dynamic vertex buffer
    constexpr u32 BatchQuads = 256;
    const u32 Total = u32(Points.size() / 4);
    for (u32 First = 0; First < Total; First += BatchQuads) {
        const u32 Quads = std::min(BatchQuads, Total - First);
        u32 Offset = 0;
        FVF::L* Vertices = (FVF::L*)RCache.Vertex.Lock(Quads * 4, g_puddles->vb_stride, Offset);
        for (u32 Vertex = 0; Vertex < Quads * 4; ++Vertex, ++Vertices)
            Vertices->set(Points[First * 4 + Vertex], 0xffffffff);
        RCache.Vertex.Unlock(Quads * 4, g_puddles->vb_stride);
        RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, Quads * 4, 0, Quads * 2);
    }

    RCache.set_CullMode(CULL_CCW);
}
