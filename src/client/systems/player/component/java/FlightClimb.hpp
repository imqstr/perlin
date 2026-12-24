#pragma once

namespace perlin::movement {
    // Blocks do not stop the climb of a flight, only its movement.
    struct FlightClimb {
        double speed = 0;
    };
}
