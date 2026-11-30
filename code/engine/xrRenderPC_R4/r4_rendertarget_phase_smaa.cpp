#include "stdafx.h"
#include "r4_rendertarget.h"

// SMAA (subpixel morphological anti-aliasing, http://www.iryoku.com/smaa/): the edges of the finished frame are
// found and blended in three full-screen passes, as the IX-Ray engine does it. It works on the frame without
// MSAA, where the lighting passes run once a pixel instead of once a sample: the cheap way to smooth edges at a
// high resolution. Console: r4_aa_mode st_opt_aa_smaa (the advanced video options have it); MSAA is then off,
// from the next start of the game.
//   1. smaa_edge:   the frame          -> where the edges are
//   2. smaa_weight: the edges          -> how much each edge pixel blends with its neighbours
//   3. smaa_blend:  the frame, weights -> the frame with its edges blended
// It runs before the final combine (bloom, depth of field, distortion), which reads the result as the frame.

bool CRender::SmaaEnabled() const { return !o.dx10_msaa && ps_r4_aa_mode == 1; }

void CRenderTarget::phase_smaa() {
    PIX_EVENT(phase_smaa);

    // A quad over the screen (the vertex shaders take pixels)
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

    const FLOAT Black[4] = { 0.f, 0.f, 0.f, 0.f };
    RCache.set_xform_world(Fidentity);
    RCache.set_CullMode(CULL_NONE);
    RCache.set_Stencil(FALSE);
    RCache.set_Geometry(g_combine);

    // 1. the edges; pixels that are none are discarded, so everything starts as "no edge"
    u_setrt(rt_smaa_edges, nullptr, nullptr, HW.pBaseZB);
    HW.pContext->ClearRenderTargetView(rt_smaa_edges->pRT, Black);
    RCache.set_Shader(s_smaa_edge);
    RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);

    // 2. the blending weights
    u_setrt(rt_smaa_weights, nullptr, nullptr, HW.pBaseZB);
    RCache.set_Shader(s_smaa_weight);
    RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);

    // 3. the blended frame, which then takes the place of the frame
    u_setrt(rt_smaa_frame, nullptr, nullptr, HW.pBaseZB);
    RCache.set_Shader(s_smaa_blend);
    RCache.Render(D3DPT_TRIANGLELIST, Offset, 0, 4, 0, 2);
    HW.pContext->CopyResource(rt_Generic_0->pTexture->surface_get(), rt_smaa_frame->pTexture->surface_get());

    RCache.set_CullMode(CULL_CCW);
}
