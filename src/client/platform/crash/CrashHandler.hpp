#pragma once

#include "util/Platform.hpp"

#include <atomic>
#include <string>

#if defined(__GLIBC__) || defined(__ANDROID__) || (defined(__APPLE__) && !defined(PERLIN_IOS))
#define PERLIN_CRASH_SIGNALS 1
#endif

namespace perlin::platform {
    struct LogOutput {
        std::string run;
        int file = -1, terminal = -1;
        // What the game has printed and the log does not have yet.
        int pending = -1;
        // Set while the thread that writes the log holds lines that it took from there.
        const std::atomic_flag* writing = nullptr;
    };

    // The other systems have no handler, so nothing there can tell a crash from any other end.
    inline constexpr bool kDetectsCrashes =
#if defined(PERLIN_CRASH_SIGNALS) || (defined(_WIN32) && !defined(PERLIN_UWP))
        true;
#else
        false;
#endif

    void InstallCrashHandler(const std::string& dataDir, const LogOutput& log);
    void ArmCrashMarker();
    void DisarmCrashMarker();
#if defined(__ANDROID__)
    // Android can repair a fault after the handler has run. Call it every few seconds.
    void ForgetSurvivedCrash();
#endif
}
