#pragma once
#include "client/systems/player/component/bedrock/PredictedTick.hpp"
#include "client/systems/player/component/bedrock/UpcomingUpdates.hpp"

#include <cstddef>

namespace perlin::movement {
    bool agrees(const physics::State& predicted, const session::ServerMotion& server);
    void place(physics::State& predicted, const session::ServerMotion& server);

    // Both put the change into the tick after the stamp and return it, or keep it for the next tick.
    size_t correctMotion(PredictedTicks& history, UpcomingUpdates& upcoming, int rewindWindow,
                         const session::MotionUpdate& update);
    size_t insertTeleport(PredictedTicks& history, UpcomingUpdates& upcoming,
                          const session::ServerMotion& teleport);

    // The freeze strength now, when the server's value for an earlier tick is not ours.
    float correctFreeze(const PredictedTicks& history, const session::FreezeUpdate& update, float strength);
}
