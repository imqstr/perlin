#pragma once
#include "client/systems/config/Options.hpp"
#include "client/platform/LaunchArgs.hpp"

namespace perlin {

    struct LaunchEffects {
        bool signOut = false;
    };

    LaunchEffects ApplyLaunchOverrides(Options& options, const LaunchArgs& args);

}
