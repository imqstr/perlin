#include "util/DeviceOs.hpp"

#if defined(__APPLE__)
#include <TargetConditionals.h>
#elif defined(__EMSCRIPTEN__)
#include <emscripten.h>

// clang-format off
EM_JS(int, perlin_js_device_os, (), {
    const agent = navigator.userAgent;
    if (agent.includes('Android'))
        return 1;
    if (agent.includes('iPhone') || agent.includes('iPad'))
        return 2;
    if (agent.includes('Macintosh'))
        return 3;
    return agent.includes('Windows') ? 8 : 15;
});
// clang-format on
#endif

namespace perlin {
    DeviceOs CurrentDeviceOs() {
#if defined(__EMSCRIPTEN__)
        return static_cast<DeviceOs>(perlin_js_device_os());
#elif defined(PERLIN_UWP)
        return DeviceOs::Xbox;
#elif defined(_WIN32)
        return DeviceOs::Win32;
#elif defined(__ANDROID__)
        return DeviceOs::Android;
#elif defined(__APPLE__) && TARGET_OS_TV
        return DeviceOs::TvOs;
#elif defined(__APPLE__) && TARGET_OS_IPHONE
        return DeviceOs::Ios;
#elif defined(__APPLE__)
        return DeviceOs::MacOs;
#else
        // Bedrock has no number for the BSDs, so they count as Linux.
        return DeviceOs::Linux;
#endif
    }
}
