#include "client/application/LaunchOverrides.hpp"

namespace perlin {

    LaunchEffects ApplyLaunchOverrides(Options& options, const LaunchArgs& args) {
        LaunchEffects effects;
        if (!args.server.empty())
            options.server = args.server;
        if (!args.playerName.empty())
            options.playerName = args.playerName;
        // With both flags, clear the saved account before starting a new login.
        if (args.logout) {
            effects.signOut = true;
            options.onlineLogin = false;
        }
        if (args.login)
            options.onlineLogin = true;
        return effects;
    }

}
