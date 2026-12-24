#pragma once

namespace perlin::entity {
    // The direction and slope of the rail under a minecart, in degrees.
    struct RailRide {
        float railYaw = 0.0f, prevRailYaw = 0.0f;
        float railTilt = 0.0f, prevRailTilt = 0.0f;
        bool onRail = false;
    };
}
