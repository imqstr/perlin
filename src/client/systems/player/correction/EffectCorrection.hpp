#pragma once
#include "client/systems/player/component/bedrock/PredictedTick.hpp"
#include "client/systems/player/component/bedrock/UpcomingUpdates.hpp"

#include <cstddef>
#include <span>

namespace perlin::movement {
    // The update as it stands at the end of the given tick.
    session::EffectUpdate aged(session::EffectUpdate update, uint64_t tick);

    // Both return the first tick to simulate again.
    size_t correctEffects(PredictedTicks& history, UpcomingUpdates& upcoming,
                          std::span<const session::EffectUpdate> updates, uint64_t lastSent);
    size_t correctMovementEffects(PredictedTicks& history, UpcomingUpdates& upcoming,
                                  std::span<const session::ServerMovementEffect> effects);
}
