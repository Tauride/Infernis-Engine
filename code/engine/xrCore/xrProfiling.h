#pragma once

// Profiler instrumentation: Tracy (https://github.com/wolfpld/tracy, client in
// code/3rd-party/tracy). The CMake option XR_TRACY (x64) defines TRACY_ENABLE for every
// project and builds the Tracy client into xrCore.dll; without it every macro below
// compiles to nothing. See tests/autotest/README.md, "Frame times and the Tracy profiler".
//
//   XR_PROFILE_ZONE("name")             timed zone until the end of the scope; one per
//                                       scope, the name must be a literal
//   XR_PROFILE_ZONE_NAMED(var, "name")  the same with its own variable name, for a
//                                       second zone in one scope
//   XR_PROFILE_ZONE_TEXT(str)           attach a C string (a file or section name) to
//                                       the current scope's zone (NULL: none)
//   XR_PROFILE_FRAME()                  end of a frame (main thread, once a frame)
//   XR_PROFILE_PLOT("name", value)      value of a plot (literal name; s64, float or
//                                       double)
//   XR_PROFILE_MESSAGE(str)             message on the timeline (any C string)
//   XR_PROFILE_THREAD_NAME(str)         thread name shown in the profiler
//   XR_PROFILE_CONNECTED()              true while a profiler is connected: guard for
//                                       work done only for the profiler (name lookups)
//
// The renderers' PIX_EVENT(name) (xrRenderCommon/Debug/dxPixEventWrapper.h) is a zone as
// well, and on the DX11 renderer also a GPU zone.

#ifdef TRACY_ENABLE

#pragma warning(push, 3)
#include <tracy/Tracy.hpp>
#pragma warning(pop)
#include <string.h>

#define XR_PROFILE_ZONE(name) ZoneScopedN(name)
#define XR_PROFILE_ZONE_NAMED(var, name) ZoneNamedN(var, name, true)
#define XR_PROFILE_ZONE_TEXT(str)                 \
    do {                                          \
        const char* _xr_zt = (str);               \
        if (_xr_zt)                               \
            ZoneText(_xr_zt, strlen(_xr_zt));     \
    } while (0)
#define XR_PROFILE_FRAME() FrameMark
#define XR_PROFILE_PLOT(name, value) TracyPlot(name, value)
#define XR_PROFILE_MESSAGE(str)                   \
    do {                                          \
        const char* _xr_pm = (str);               \
        if (_xr_pm)                               \
            TracyMessage(_xr_pm, strlen(_xr_pm)); \
    } while (0)
#define XR_PROFILE_THREAD_NAME(str) tracy::SetThreadName(str)
#define XR_PROFILE_CONNECTED() TracyIsConnected

#else // TRACY_ENABLE

#define XR_PROFILE_ZONE(name)
#define XR_PROFILE_ZONE_NAMED(var, name)
#define XR_PROFILE_ZONE_TEXT(str) \
    do {                          \
    } while (0)
#define XR_PROFILE_FRAME() \
    do {                   \
    } while (0)
#define XR_PROFILE_PLOT(name, value) \
    do {                             \
    } while (0)
#define XR_PROFILE_MESSAGE(str) \
    do {                        \
    } while (0)
#define XR_PROFILE_THREAD_NAME(str) \
    do {                            \
    } while (0)
#define XR_PROFILE_CONNECTED() false

#endif // TRACY_ENABLE
