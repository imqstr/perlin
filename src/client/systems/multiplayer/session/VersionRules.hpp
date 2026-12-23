#pragma once
#include "client/systems/model/PlayerModel.hpp"
#include "network/java/JavaVersions.hpp"

#include <cstdint>

namespace perlin {
    enum class PickRules : uint8_t { Bedrock, Java189, JavaModern };
}

namespace perlin::physics {
    struct State;
}

namespace perlin::session {
    struct EyePose {
        bool sneaking = false, sleeping = false, gliding = false;
        bool horizontal = false;
    };

    struct VersionRules {
        float (*eyeHeight)(const physics::State& state, const EyePose& pose);
        float standingEye;
        PickRules pick;
        PlayerModel playerModel;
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
