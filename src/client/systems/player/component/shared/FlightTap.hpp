#pragma once

namespace perlin::movement {
    // The first jump of a double jump. A second one within its time toggles the flight.
    struct FlightTap {
        int ticks = 7;
    };
}
