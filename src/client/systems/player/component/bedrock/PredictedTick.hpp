#pragma once
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/systems/player/component/shared/TickHistory.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace perlin::movement {
    struct PredictedTick {
        uint64_t tick = 0;
        bool simulated = false;
        physics::Input input;
        physics::Attributes attributes;
        session::MovementAttributeState movementAttribute;
        std::array<bool, 4> attributePresence{};
        std::vector<session::AttributeUpdate> attributeUpdates;
        std::vector<session::EffectState> effects;
        std::vector<session::EffectUpdate> effectUpdates;
        float yaw = 0;
        physics::State before;
        physics::State after;
        std::optional<std::array<double, 3>> motion;
        std::optional<session::ServerMotion> teleport;

        float freeze = 0;
        bool freezeRising = false;
    };

    using PredictedTicks = TickHistory<PredictedTick>;
}
