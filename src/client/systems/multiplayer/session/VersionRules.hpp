#pragma once
#include "client/systems/model/PlayerModel.hpp"
#include "network/java/JavaVersions.hpp"

#include <optional>
#include <string_view>

namespace perlin::physics {
    struct State;
}

namespace perlin::session {
    struct EyePose {
        bool sneaking = false, sleeping = false, gliding = false;
        bool horizontal = false;
    };

    struct PickRules {
        // How much the entity's box grows, or none when the crosshair passes through it.
        std::optional<double> (*entityMargin)(std::string_view type);
        // An entity out of its own reach still covers the block behind it.
        bool farEntityCoversBlock = false;
        // An entity must be nearer than the block by its margin.
        bool entityNeedsLead = false;
    };

    struct VersionRules {
        float (*eyeHeight)(const physics::State& state, const EyePose& pose);
        float standingEye;
        PickRules pick;
        PlayerModel playerModel;
        // Adds a frame to the clock and takes out the whole ticks.
        int (*dueTicks)(double& clock, double seconds);
        bool easesEyeHeight = false;
        bool playerTicksFirst = false;
        bool offhand = false;
        bool attackCooldown = false;
        bool everyUseSlows = false;
        bool predictsItemWear = false;
        bool settlesUseInTick = false;
        int bottomY, topY;
    };

    extern const VersionRules bedrockRules;
    const VersionRules& javaRules(java::Version version);
}
