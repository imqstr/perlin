#pragma once

namespace perlin::physics {
    // How a block shapes the current of the liquid beside it.
    struct LiquidWall {
        // Liquid cannot run over its edge into the cell below.
        bool stopsFlow = false;
        // Falling liquid along it pulls down.
        bool guidesFall = false;
    };

    inline constexpr LiquidWall kNoLiquidWall{};
    inline constexpr LiquidWall kFullLiquidWall{.stopsFlow = true, .guidesFall = true};
}
