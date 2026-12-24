#pragma once
#include "world/level/Level.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <shared_mutex>

namespace perlin {
    // The blocks from 15 below to 16 above a position on each axis, taken from the level in one go.
    class NearbyBlocks {
    public:
        NearbyBlocks(const Level& level, int x, int y, int z)
            : firstX((x - 15) >> 4), firstY((y - 15) >> 4), firstZ((z - 15) >> 4) {
            std::shared_lock lock(level.mutex);
            for (int cz = 0; cz < kSide; ++cz)
                for (int cx = 0; cx < kSide; ++cx) {
                    const auto chunk = level.chunks.find({firstX + cx, firstZ + cz});
                    if (chunk == level.chunks.end())
                        continue;
                    for (int cy = 0; cy < kSide; ++cy)
                        sections[Index(cx, cy, cz)] = chunk->second.SharedSection((firstY + cy) * 16);
                }
        }

        uint16_t Get(int x, int y, int z) const {
            const auto& section = sections[Index((x >> 4) - firstX, (y >> 4) - firstY, (z >> 4) - firstZ)];
            return section ? section->Block(CellIndex(x & 15, y, z & 15)) : 0;
        }

    private:
        static constexpr int kSide = 3;
        static constexpr size_t Index(int cx, int cy, int cz) {
            return static_cast<size_t>((cz * kSide + cx) * kSide + cy);
        }
        int firstX, firstY, firstZ;
        std::array<std::shared_ptr<const ChunkSection>, kSide * kSide * kSide> sections;
    };
}
