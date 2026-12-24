#pragma once
#include "client/systems/player/component/bedrock/PredictedTick.hpp"

#include <cstddef>
#include <optional>

namespace perlin::movement {
    struct MovementFlags {
        bool sprinting = false, gliding = false, swimming = false, crawling = false;
    };

    // What the server's flags change now. An empty value keeps ours.
    struct MovementFlagCorrection {
        size_t firstReplayed;
        std::optional<bool> sprinting, gliding, swimming, crawling;
    };

    // A flag that disagrees with its tick replaces ours until our own input changes it again.
    MovementFlagCorrection correctMovementFlags(PredictedTicks& history, int rewindWindow,
                                                const session::MovementFlagUpdate& update, MovementFlags now,
                                                const physics::State& state);

    struct BodySizeCorrection {
        size_t firstReplayed;
        // Whether the size also counts now.
        bool applies = false;
    };

    // The server's size replaces ours until the pose changes.
    BodySizeCorrection correctBodySize(PredictedTicks& history, int rewindWindow,
                                       const session::BodySizeUpdate& update);
}
