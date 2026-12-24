#pragma once
#include <cstdint>
#include <string>
#include "client/systems/diagnostics/ProfileSettings.hpp"
#include "client/systems/replay/RenderPlan.hpp"

namespace perlin {
    struct LaunchArgs {
        std::string server;
        std::string playerName;
        std::string skin;
        std::string cape;
        bool slimArms = false;
        bool login = false;
        bool offline = false;
        std::string transport;
        bool logout = false;
        bool secure = false;
        bool acceptEula = false;
        std::string stun;
        bool hidden = false;
        bool headless = false;
        bool exportRequested = false;
        bool keepRunning = false;
        bool preview = false;
        std::string replayPath;
        std::string worldPath;
        // --size: the window's initial size, or the offscreen render size with --headless. 0 = default.
        int width = 0;
        int height = 0;
        replay::RenderPlan renderPlan; // --export-config
        double headlessTimeout = 0;
        int controlPort = 0;
        double benchmarkSeconds = 0;
        uint64_t benchmarkSeed = 0;
        std::string benchmarkOut;
        double benchmarkWarmup = -1;
        bool benchmarkStill = false;
        std::string benchmarkCommands;
        diagnostics::ProfileRequest profile;
    };

    LaunchArgs ParseLaunchArgs(int argc, char** argv);
    // Somebody plays: not a test, a benchmark, an export, a preview or a run without a window.
    bool IsPlayed(const LaunchArgs& args);
}
