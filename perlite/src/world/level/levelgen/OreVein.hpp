#pragma once
#include "world/level/levelgen/bedrock/Random.hpp"

#include <array>
#include <cmath>

namespace perlin::server {
    // The spheres that make up an ore vein, centred eight blocks beyond the sampled position.
    class OreVein {
    public:
        static constexpr int kMaxSize = 64;
        OreVein(bedrock::MersenneTwister& random, int x, int y, int z, int size);

        // Calls visit(x, y, z) for every block inside a sphere, sphere by sphere.
        template <class Visit> void ForEach(Visit&& visit) const {
            for (int i = 0; i < size; ++i) {
                const auto& [cx, cy, cz, radius] = spheres[static_cast<size_t>(i)];
                const float squared = radius * radius;
                for (int x = static_cast<int>(std::floor(cx - radius)); x <= cx + radius; ++x) {
                    const float a = x + 0.5f - cx;
                    for (int y = static_cast<int>(std::floor(cy - radius)); y <= cy + radius; ++y) {
                        const float b = y + 0.5f - cy;
                        for (int z = static_cast<int>(std::floor(cz - radius)); z <= cz + radius; ++z) {
                            const float c = z + 0.5f - cz;
                            if (a * a + b * b + c * c < squared) {
                                visit(x, y, z);
                            }
                        }
                    }
                }
            }
        }

    private:
        struct Sphere {
            float x, y, z, radius;
        };
        std::array<Sphere, kMaxSize> spheres;
        int size;
    };
}
