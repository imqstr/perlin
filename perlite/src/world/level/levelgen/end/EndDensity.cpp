#include "world/level/levelgen/end/EndDensity.hpp"

#include "world/level/levelgen/bedrock/OverworldNoise.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace perlin::server::theend {
    namespace {
        constexpr int kIslandReach = 12;
    }

    IslandField::IslandField(const bedrock::SurfaceSimplex& noise, int minChunkX, int minChunkZ,
                             int maxChunkX, int maxChunkZ) {
        for (int x = minChunkX - kIslandReach; x <= maxChunkX + kIslandReach; ++x) {
            for (int z = minChunkZ - kIslandReach; z <= maxChunkZ + kIslandReach; ++z) {
                const int64_t wx = x, wz = z;
                if (wx * wx + wz * wz <= 4096 ||
                    noise.Sample2d(static_cast<float>(x), static_cast<float>(z)) >= -0.9f) {
                    continue;
                }
                islands.push_back(
                    {x, z, static_cast<float>((std::abs(wx) * 3439 + std::abs(wz) * 147) % 13 + 9)});
            }
        }
    }

    float IslandField::Height(int cellX, int cellZ) const {
        const int chunkX = cellX >> 1, chunkZ = cellZ >> 1;
        const float x = static_cast<float>(cellX), z = static_cast<float>(cellZ);
        float result = std::clamp(100.0f - std::sqrt(x * x + z * z) * 8.0f, -100.0f, 80.0f);
        for (const Island& island : islands) {
            if (std::abs(island.x - chunkX) > kIslandReach || std::abs(island.z - chunkZ) > kIslandReach) {
                continue;
            }
            const float dx = static_cast<float>(cellX - island.x * 2),
                        dz = static_cast<float>(cellZ - island.z * 2);
            result = std::max(
                result, std::clamp(100.0f - std::sqrt(dx * dx + dz * dz) * island.size, -100.0f, 80.0f));
        }
        return result;
    }

    // The island noise follows the density stacks in the same random stream.
    Density::Density(int64_t seed) {
        bedrock::MersenneTwister random(static_cast<uint32_t>(seed));
        for (int i = 0; i < 16; ++i) {
            minimum.emplace_back(random);
        }
        for (int i = 0; i < 16; ++i) {
            maximum.emplace_back(random);
        }
        for (int i = 0; i < 8; ++i) {
            blend.emplace_back(random);
        }
        islands.emplace(random, false);
    }

    Density::Grid Density::Corners(int cx, int cz, const IslandField& field) const {
        Grid low{}, high{}, main{};
        constexpr float horizontal = 1368.824f, vertical = 684.412f;
        float frequency = 1.0f;
        for (size_t i = 0; i < minimum.size(); ++i, frequency *= 0.5f) {
            minimum[i].Add(low, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            maximum[i].Add(high, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            if (i < blend.size()) {
                blend[i].Add(main, kGridWidth, kGridHeight, cx, cz, horizontal / 80.0f, vertical / 160.0f,
                             frequency);
            }
        }
        for (int x = 0; x < kGridWidth; ++x) {
            for (int z = 0; z < kGridWidth; ++z) {
                const float island = field.Height(cx * 2 + x, cz * 2 + z);
                for (int y = 0; y < kGridHeight; ++y) {
                    const size_t i = static_cast<size_t>((x * kGridWidth + z) * kGridHeight + y);
                    const float mix = std::clamp((main[i] / 10.0f + 1.0f) * 0.5f, 0.0f, 1.0f);
                    float d = bedrock::Lerp(mix, low[i] / 512.0f, high[i] / 512.0f) + island - 8.0f;
                    if (y > 14) {
                        d = bedrock::Lerp(std::clamp((y - 14) / 64.0f, 0.0f, 1.0f), d, -3000.0f);
                    }
                    if (y < 8) {
                        d = bedrock::Lerp(std::clamp((8 - y) / 7.0f, 0.0f, 1.0f), d, -30.0f);
                    }
                    low[i] = d;
                }
            }
        }
        return low;
    }

    void Density::Fill(int cx, int cz, const IslandField& field,
                       std::span<float, 16 * 16 * kTerrainHeight> out) const {
        const Grid grid = Corners(cx, cz, field);
        const auto at = [&](int x, int z, int y) {
            return grid[static_cast<size_t>((x * kGridWidth + z) * kGridHeight + y)];
        };
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                const int a = x / 8, b = z / 8;
                const float dx = (x % 8) / 8.0f, dz = (z % 8) / 8.0f;
                const auto plane = [&](int t) {
                    return bedrock::Lerp(dz, bedrock::Lerp(dx, at(a, b, t), at(a + 1, b, t)),
                                         bedrock::Lerp(dx, at(a, b + 1, t), at(a + 1, b + 1, t)));
                };
                float below = plane(0);
                for (int cell = 0; cell < kGridHeight - 1; ++cell) {
                    const float above = plane(cell + 1);
                    for (int y = 0; y < 4; ++y) {
                        out[static_cast<size_t>((x * 16 + z) * kTerrainHeight + cell * 4 + y)] =
                            bedrock::Lerp(y / 4.0f, below, above);
                    }
                    below = above;
                }
            }
        }
    }
}
