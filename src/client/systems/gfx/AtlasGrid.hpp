#pragma once
#include <cstdint>

namespace perlin {
    // An atlas page always holds this many tiles, whatever the device's texture array limit.
    inline constexpr int kAtlasPageTiles = 2048;
    inline constexpr int kAtlasMaxPages = 4;

    // Tiles per side of one texture layer: 1 when the device has a layer for every tile of a page.
    // Some phones stop at 256 layers, fewer than the vanilla blocks need.
    constexpr int AtlasGrid(int maxLayers) {
        int grid = 1;
        while (kAtlasPageTiles / (grid * grid) > maxLayers)
            grid *= 2;
        return grid;
    }

    // Where a page keeps a tile; x and y count tiles. atlas_pages.slang does the same split.
    struct AtlasCell {
        uint32_t layer, x, y;
    };
    constexpr AtlasCell AtlasCellOf(int index, int grid) {
        const int cell = index % (grid * grid);
        return {static_cast<uint32_t>(index / (grid * grid)), static_cast<uint32_t>(cell % grid),
                static_cast<uint32_t>(cell / grid)};
    }
}
