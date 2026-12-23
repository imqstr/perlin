#include "world/level/levelgen/OreVein.hpp"

namespace perlin::server {
    namespace {
        // The game's sine table, indexed by angles of a 65536th of a turn.
        float TableSine(float angle) {
            static const auto table = [] {
                std::array<float, 65536> values{};
                for (size_t i = 0; i < values.size(); ++i) {
                    values[i] = static_cast<float>(std::sin(i * (6.28318530717958647692 / 65536.0)));
                }
                return values;
            }();
            return table[static_cast<uint16_t>(static_cast<int>(angle))];
        }
    }

    OreVein::OreVein(bedrock::MersenneTwister& random, int x, int y, int z, int veinSize) : size(veinSize) {
        constexpr float pi = 3.1415927410125732f, angleScale = 10430.3779296875f, quarterTurn = 16384.0f;
        const float angle = random.NextFloat() * pi * angleScale, spread = size * 0.125f;
        const float dx = TableSine(angle) * spread, dz = TableSine(angle + quarterTurn) * spread;
        const float x0 = (dx + 8.0f) + x, x1 = (8.0f - dx) + x;
        const float z0 = (dz + 8.0f) + z, z1 = (8.0f - dz) + z;
        const float y0 = (random.NextInt(3) - 2) + y, y1 = (random.NextInt(3) - 2) + y;
        const float step = 1.0f / size;
        for (int i = 0; i < size; ++i) {
            const float thickness = TableSine((i * (step * pi)) * angleScale) + 1.0f;
            spheres[static_cast<size_t>(i)] = {
                x0 + ((x1 - x0) * i) * step, y0 + ((y1 - y0) * i) * step, z0 + ((z1 - z0) * i) * step,
                (thickness * (random.NextFloat() * size * 0.0625f) + 1.0f) * 0.5f};
        }
    }
}
