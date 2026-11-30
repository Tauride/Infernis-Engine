#ifndef dxPixEventWrapper_included
#define dxPixEventWrapper_included
#pragma once

// PIX_EVENT(Name): a named part of the frame. In debug builds a PIX event; in builds with
// the Tracy profiler (XR_TRACY) a CPU zone and, on the DX11 renderer, a GPU zone as well
// (the time the GPU spent on what was drawn inside the scope).

#if defined(TRACY_ENABLE) && defined(USE_DX11)

#pragma warning(push, 3)
#include <tracy/TracyD3D11.hpp>
#pragma warning(pop)

// The GPU profiling context of the device: made when a profiler first connects, NULL
// until then (dx10HW.cpp)
extern tracy::D3D11Ctx* g_tracy_gpu;
void tracy_gpu_frame();

#define PIX_EVENT(Name)                              \
    ZoneNamedN(xrTracyCpu_##Name, #Name, true);      \
    TracyD3D11NamedZone(g_tracy_gpu, xrTracyGpu_##Name, #Name, g_tracy_gpu != nullptr)

// once a frame, after Present
#define PIX_GPU_COLLECT() tracy_gpu_frame()

#elif defined(TRACY_ENABLE)

#define PIX_EVENT(Name) ZoneNamedN(xrTracyCpu_##Name, #Name, true)
#define PIX_GPU_COLLECT() \
    do {                  \
    } while (0)

#elif defined(DEBUG)

#define PIX_EVENT(Name) dxPixEventWrapper pixEvent##Name(L#Name)
#define PIX_GPU_COLLECT() \
    do {                  \
    } while (0)

class dxPixEventWrapper {
public:
    dxPixEventWrapper(LPCWSTR wszName) {
        D3DPERF_BeginEvent(D3DCOLOR_RGBA(127, 0, 0, 255), wszName);
    }
    ~dxPixEventWrapper() { D3DPERF_EndEvent(); }
};
#else //	DEBUG

#define PIX_EVENT(Name) \
    { ; }
#define PIX_GPU_COLLECT() \
    do {                  \
    } while (0)

#endif //	DEBUG

#endif //	dxPixEventWrapper_included
