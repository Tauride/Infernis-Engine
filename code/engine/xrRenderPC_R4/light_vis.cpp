#include "StdAfx.h"
#include "xrRenderCommon/light.h"
#include "xrEngine/cl_intersect.h"

const u32 delay_small_min = 1;
const u32 delay_small_max = 3;
const u32 delay_large_min = 10;
const u32 delay_large_max = 20;
const u32 cullfragments = 4;

// A query that the GPU has not answered after this many frames is given up
const u32 query_frames_max = 60;

// The lights that wait for the result of a query issued in an earlier frame. Every light's
// destructor looks into the list, and a light can go as late as the renderer's own static
// destruction, in whatever order the files come: so the list is made on first use and never
// destroyed.
static xr_vector<light*>& waiting_lights() {
    static xr_vector<light*>* list = xr_new<xr_vector<light*>>();
    return *list;
}
#define s_waiting waiting_lights()

void light::vis_forget() {
    if (vis.pending && vis.query_gen == RImplementation.HWOCC.occq_generation())
        RImplementation.HWOCC.occq_free(vis.query_id);
    vis.pending = false;
    s_waiting.erase(std::remove(s_waiting.begin(), s_waiting.end(), this), s_waiting.end());
}

// A light that left the view with a query in flight would keep the query until it is seen
// again, and the pool has a fixed number of them. Its answer is of no use by then either:
// the light is drawn when it comes back, and tested again.
void light::vis_sweep() {
    const u32 frame = Device.dwFrame;
    for (u32 it = 0; it < s_waiting.size();) {
        light* L = s_waiting[it];
        if (L->vis.pending && frame - L->vis.seen_frame <= 1) {
            it++;
            continue;
        }
        if (L->vis.pending) {
            if (L->vis.query_gen == RImplementation.HWOCC.occq_generation())
                RImplementation.HWOCC.occq_free(L->vis.query_id);
            L->vis.pending = false;
            L->vis.visible = true;
            L->vis.frame2test = 0;
        }
        s_waiting[it] = s_waiting.back();
        s_waiting.pop_back();
    }
}

void light::vis_prepare() {
    if (int(indirect_photons) != ps_r2_GI_photons)
        gi_generate();

    //	. test is sheduled for future	= keep old result
    //	. test time comes :)
    //		. camera inside light volume	= visible,	shedule for 'small' interval
    //		. perform testing				= ???,		pending

    u32 frame = Device.dwFrame;
    vis.seen_frame = frame;
    if (vis.pending)
        return; // a query from an earlier frame is still in flight: vis_update reads it
    if (frame < vis.frame2test)
        return;

    float safe_area = VIEWPORT_NEAR;
    {
        float a0 = deg2rad(Device.fFOV * Device.fASPECT / 2.f);
        float a1 = deg2rad(Device.fFOV / 2.f);
        float x0 = VIEWPORT_NEAR / std::cos(a0);
        float x1 = VIEWPORT_NEAR / std::cos(a1);
        float c = std::sqrt(x0 * x0 + x1 * x1);
        safe_area = std::max(std::max(VIEWPORT_NEAR, std::max(x0, x1)), c);
    }

    // Msg	("sc[%f,%f,%f]/c[%f,%f,%f] -
    // sr[%f]/r[%f]",VPUSH(spatial.center),VPUSH(position),spatial.radius,range);  Msg
    // ("dist:%f, sa:%f",Device.vCameraPosition.distance_to(spatial.center),safe_area);
    bool skiptest = false;
    if (ps_r2_ls_flags.test(R2FLAG_EXP_DONT_TEST_UNSHADOWED) && !flags.bShadow)
        skiptest = true;
    if (ps_r2_ls_flags.test(R2FLAG_EXP_DONT_TEST_SHADOWED) && flags.bShadow)
        skiptest = true;

    //	TODO: DX10: Remove this pessimization
    // skiptest	= true;

    if (skiptest || Device.vCameraPosition.distance_to(spatial.sphere.P) <=
                        (spatial.sphere.R * 1.01f + safe_area)) { // small error
        vis.visible = true;
        vis.pending = false;
        vis.frame2test = frame + ::Random.randI(delay_small_min, delay_small_max);
        //	TODO: DX10: Remove this pessimisation
        // vis.frame2test	=	frame	+ 1;
        return;
    }

    // testing
    vis.pending = true;
    vis.query_frame = frame;
    vis.query_gen = RImplementation.HWOCC.occq_generation();
    xform_calc();
    RCache.set_xform_world(m_xform);
    vis.query_order = RImplementation.occq_begin(vis.query_id);
    //	Hack: Igor. Light is visible if it's frutum is visible. (Only for volumetric)
    //	Hope it won't slow down too much since there's not too much volumetric lights
    //	TODO: sort for performance improvement if this technique hurts
    if ((flags.type == IRender_Light::SPOT) && flags.bShadow && flags.bVolumetric)
        RCache.set_Stencil(FALSE);
    else
        RCache.set_Stencil(TRUE, D3DCMP_LESSEQUAL, 0x01, 0xff, 0x00);
    RImplementation.Target->draw_volume(this);
    RImplementation.occq_end(vis.query_id);
    if (std::find(s_waiting.begin(), s_waiting.end(), this) == s_waiting.end())
        s_waiting.push_back(this);
}

void light::vis_update() {
    //	. not pending	->>> return (early out)
    //	. test-result:	visible:
    //		. shedule for 'large' interval
    //	. test-result:	invisible:
    //		. shedule for 'next-frame' interval

    if (!vis.pending)
        return;

    u32 frame = Device.dwFrame;
    u64 fragments = 0;
    if (ps_r4_occq_async) {
        // Without a wait: the frame does not stop until the GPU has drawn what the query
        // counts. A result that is not there yet leaves the light as it was, and it is
        // asked for again in the next frame.
        if (vis.query_gen != RImplementation.HWOCC.occq_generation() ||
            frame - vis.query_frame > query_frames_max) {
            // The query went with a device reset, or the GPU never answered it. Draw the
            // light and test it again. (A light that was out of sight is not here: vis_sweep
            // took its query back. An answer that is only late is waited for.)
            if (vis.query_gen == RImplementation.HWOCC.occq_generation())
                RImplementation.HWOCC.occq_free(vis.query_id);
            vis.visible = true;
            vis.pending = false;
            vis.frame2test = frame + 1;
            return;
        }
        R_occlusion::occq_result result = 0;
        if (!RImplementation.HWOCC.occq_try_get(vis.query_id, result))
            return;
        fragments = result;
    } else {
        if (vis.query_gen != RImplementation.HWOCC.occq_generation()) {
            vis.visible = true;
            vis.pending = false;
            vis.frame2test = frame + 1;
            return;
        }
        fragments = RImplementation.occq_get(vis.query_id);
    }
    // Log					("",fragments);
    vis.visible = (fragments > cullfragments);
    vis.pending = false;
    if (vis.visible) {
        vis.frame2test = frame + ::Random.randI(delay_large_min, delay_large_max);
        //	TODO: DX10: Remove this pessimisation
        // vis.frame2test	=	frame	+ 1;
    } else {
        vis.frame2test = frame + 1;
    }
}
