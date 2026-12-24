#pragma once

namespace perlin::movement {
    // Water does not push a player in the tick that ends a flight.
    struct FlewAtTickStart {};
}
