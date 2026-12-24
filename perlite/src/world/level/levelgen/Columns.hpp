#pragma once
#include "world/level/chunk/Chunk.hpp"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <optional>
#include <span>
#include <utility>

namespace perlin::server {
    // Writes columns from y 0 up (x, then z, then y) into a chunk.
    inline void StoreColumns(std::span<const uint16_t> blocks, int height, ChunkColumn& out) {
        std::array<uint16_t, kCells> cells;
        for (int y0 = 0; y0 < height; y0 += 16) {
            for (int x = 0; x < 16; ++x) {
                for (int z = 0; z < 16; ++z) {
                    const uint16_t* column = blocks.data() + (x * 16 + z) * height + y0;
                    for (int y = 0; y < 16; ++y) {
                        cells[static_cast<size_t>(CellIndex(x, y, z))] = column[y];
                    }
                }
            }
            out.SetSection((y0 - kMinY) / 16, cells.data());
        }
    }

    // The first position that matches, in squares around the start.
    template <class Matches>
    std::optional<std::pair<int, int>> SearchRings(int fromX, int fromZ, int radius, int step,
                                                   const std::atomic<bool>& cancel, Matches&& matches) {
        for (int r = 0; r <= radius / step; ++r) {
            if (cancel.load()) {
                return std::nullopt;
            }
            for (int dx = -r; dx <= r; ++dx) {
                const int stride = std::abs(dx) == r ? 1 : 2 * r;
                for (int dz = -r; dz <= r; dz += stride) {
                    const std::pair<int, int> at{fromX + dx * step, fromZ + dz * step};
                    if (matches(at.first, at.second)) {
                        return at;
                    }
                }
            }
        }
        return std::nullopt;
    }
}
