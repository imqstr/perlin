#pragma once
#include "client/systems/multiplayer/session/MovementAttribute.hpp"
#include "client/systems/player/component/bedrock/Body.hpp"
#include "client/systems/player/component/bedrock/Orders.hpp"
#include "client/systems/player/component/bedrock/SeenObstacles.hpp"
#include "client/systems/player/component/shared/TickHistory.hpp"
#include "world/movement/ShulkerLid.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace perlin::movement {
    struct PredictedTick {
        uint64_t tick = 0;
        Orders orders;
        session::MovementAttributeState movementAttribute;
        std::array<bool, 4> attributePresence{};
        std::vector<session::AttributeUpdate> attributeUpdates;
        std::vector<session::EffectState> effects;
        std::vector<session::EffectUpdate> effectUpdates;
        float yaw = 0;
        Body before;
        Body after;
        std::optional<std::array<double, 3>> motion;
        std::optional<session::ServerMotion> teleport;
        // The open shulker boxes as this tick saw them.
        std::vector<physics::ShulkerLid> lids;
        std::optional<SeenObstacles> obstacles;

        float freeze = 0;
        bool freezeRising = false;
    };

    using PredictedTicks = TickHistory<PredictedTick>;
}
