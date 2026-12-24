#pragma once
#include <array>
#include <memory>

namespace perlin::entity {
    struct FlightFrame {
        float yaw = 0.0f, y = 0.0f;
    };
    // The last ticks of a dragon, newest first. Its neck and tail follow them.
    using FlightFrames = std::array<FlightFrame, 25>;

    struct FlightHistory {
        std::shared_ptr<const FlightFrames> flightFrames;
    };
}
