#pragma once
#include "client/systems/player/component/bedrock/PredictedTick.hpp"
#include "client/systems/player/component/bedrock/UpcomingUpdates.hpp"

#include <cstddef>
#include <vector>

namespace perlin::movement {
    struct AttributeCorrection {
        size_t firstReplayed;
        // What the server changed. A value that only confirms the prediction is left out.
        std::vector<session::AttributeUpdate> changes;
    };

    AttributeCorrection correctAttributes(PredictedTicks& history, UpcomingUpdates& upcoming,
                                          std::vector<session::AttributeUpdate> updates, uint64_t lastSent);

    // Works out the walking speed again and returns the first tick where it changes.
    size_t recomputeSpeed(PredictedTicks& history, size_t from, session::MovementAttributeState movement);
}
