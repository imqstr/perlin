#pragma once

namespace perlin::movement {
    // Takes part in the movement of this tick.
    struct Travelling {};

    // How it moves. An actor held by a teleport has none of these.
    struct WaterTravel {};
    struct LavaTravel {};
    struct GlideTravel {};
    struct FlightTravel {};
    struct WalkTravel {};
}
