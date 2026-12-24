#pragma once
#include <array>

namespace perlin::entity {
    // How long each paddle has rowed, as the server counts it. Left first.
    struct BoatStroke {
        std::array<float, 2> rowTime{}, prevRowTime{}, sentRowTime{};
    };
}
