#pragma once
#include "world/level/chunk/Chunk.hpp"

#include <array>
#include <compare>
#include <cmath>
#include <cstddef>

namespace perlin::server {
    // Faces as the client numbers them: down, up, north, south, west, east.
    inline constexpr std::array<std::array<int, 3>, 6> kFaceOffsets{
        {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}}};

    struct BlockPos {
        int dimension = 0, x = 0, y = 0, z = 0;

        auto operator<=>(const BlockPos&) const = default;

        static BlockPos Containing(int dimension, double x, double y, double z) {
            return {dimension, static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)),
                    static_cast<int>(std::floor(z))};
        }
        constexpr BlockPos Offset(int dx, int dy, int dz) const {
            return {dimension, x + dx, y + dy, z + dz};
        }
        constexpr BlockPos Offset(const std::array<int, 3>& by, int steps = 1) const {
            return Offset(by[0] * steps, by[1] * steps, by[2] * steps);
        }
        constexpr BlockPos Beside(int face) const {
            return Offset(kFaceOffsets[static_cast<size_t>(face)]);
        }
        constexpr BlockPos Up(int n = 1) const {
            return Offset(0, n, 0);
        }
        constexpr BlockPos Down(int n = 1) const {
            return Offset(0, -n, 0);
        }
        constexpr ChunkPos Chunk() const {
            return {x >> 4, z >> 4};
        }
    };

    struct BlockPosHash {
        size_t operator()(const BlockPos& p) const {
            const auto part = [](int v, unsigned bits) {
                return static_cast<uint64_t>(static_cast<uint32_t>(v)) & ((uint64_t{1} << bits) - 1);
            };
            const uint64_t key =
                part(p.dimension, 2) << 62 | part(p.y + 512, 10) << 52 | part(p.x, 26) << 26 | part(p.z, 26);
            return static_cast<size_t>((key ^ (key >> 31)) * 0x9E3779B97F4A7C15ull);
        }
    };
}
