#include "world/level/levelgen/nether/NetherNoise.hpp"

#include "world/level/levelgen/GeneratorBiomes.hpp"
#include "world/level/levelgen/bedrock/OverworldNoise.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <numbers>

namespace perlin::server::nether {
    // One random stream initializes both 16-octave limit stacks and the 8-octave blend stack.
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
    }

    Density::Grid Density::Corners(int cx, int cz) const {
        Grid low{}, high{}, main{};
        constexpr float horizontal = 684.412f, vertical = 2053.236f;
        float frequency = 1.0f;
        for (size_t i = 0; i < minimum.size(); ++i, frequency *= 0.5f) {
            minimum[i].Add(low, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            maximum[i].Add(high, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            if (i < blend.size()) {
                blend[i].Add(main, kGridWidth, kGridHeight, cx, cz, horizontal / 80.0f, vertical / 60.0f,
                             frequency);
            }
        }
        // Closes the floor and the roof with a six-period cosine profile.
        std::array<float, kGridHeight> profile{};
        for (int y = 0; y < kGridHeight; ++y) {
            float adjust = std::cos(static_cast<float>(y) * std::numbers::pi_v<float> * 6.0f / 17.0f) * 2.0f;
            const float edge = static_cast<float>(std::min(y, 16 - y));
            if (edge < 4.0f) {
                const float e = 4.0f - edge;
                adjust -= e * e * e * 10.0f;
            }
            profile[static_cast<size_t>(y)] = adjust;
        }
        for (size_t i = 0; i < low.size(); ++i) {
            const int y = static_cast<int>(i) % kGridHeight;
            const float mix = std::clamp((main[i] / 10.0f + 1.0f) * 0.5f, 0.0f, 1.0f);
            float d = bedrock::Lerp(mix, low[i] / 512.0f, high[i] / 512.0f);
            d -= profile[static_cast<size_t>(y)];
            if (y > 13) {
                d = bedrock::Lerp(static_cast<float>(y - 13) / 3.0f, d, -10.0f);
            }
            low[i] = d;
        }
        return low;
    }

    void Density::Fill(int cx, int cz, std::span<float, 16 * 16 * kHeight> out) const {
        const Grid grid = Corners(cx, cz);
        const auto at = [&](int x, int z, int y) {
            return grid[static_cast<size_t>((x * kGridWidth + z) * kGridHeight + y)];
        };
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                const int a = x / 4, b = z / 4;
                const float dx = static_cast<float>(x % 4) / 4.0f, dz = static_cast<float>(z % 4) / 4.0f;
                const auto plane = [&](int t) {
                    return bedrock::Lerp(dz, bedrock::Lerp(dx, at(a, b, t), at(a + 1, b, t)),
                                         bedrock::Lerp(dx, at(a, b + 1, t), at(a + 1, b + 1, t)));
                };
                float below = plane(0);
                for (int cell = 0; cell < kGridHeight - 1; ++cell) {
                    const float above = plane(cell + 1);
                    for (int y = 0; y < 8; ++y) {
                        out[static_cast<size_t>((x * 16 + z) * kHeight + cell * 8 + y)] =
                            bedrock::Lerp(static_cast<float>(y) / 8.0f, below, above);
                    }
                    below = above;
                }
            }
        }
    }

    Climate::Climate(int64_t seed) {
        for (size_t i = 0; i < fields.size(); ++i) {
            bedrock::MersenneTwister random(static_cast<uint32_t>(seed) + static_cast<uint32_t>(i));
            for (int octave = 0; octave < 4; ++octave) {
                fields[i].emplace_back(random);
            }
        }
    }

    // Temperature and humidity.
    std::array<float, 2> Climate::At(int x, int z) const {
        std::array<float, 2> result{};
        for (size_t i = 0; i < fields.size(); ++i) {
            for (size_t j = 0; j < fields[i].size(); ++j) {
                const bool low = (j & 1) != 0;
                const float frequency = (low ? 1.0f : 2.0f) * (j >= 2 ? 1.0181268f : 1.0f) / 512.0f;
                result[i] += fields[i][j].Sample(static_cast<float>(x) * frequency, 0.0f,
                                                 static_cast<float>(z) * frequency) *
                             (low ? 2.0f / 3.0f : 1.0f / 3.0f);
            }
            result[i] *= 1.1111111f;
        }
        return result;
    }

    BiomeGrid Climate::Biomes(int chunkX, int chunkZ) const {
        struct Site {
            int32_t temperature, humidity, offset;
            Biome biome;
        };
        static constexpr Site sites[] = {{0, 0, 0, Biome::Wastes},
                                         {4000, 0, 0, Biome::CrimsonForest},
                                         {0, -5000, 0, Biome::SoulSandValley},
                                         {-5000, 0, 1750, Biome::BasaltDeltas},
                                         {0, 5000, 3750, Biome::WarpedForest}};
        const auto quantize = [](float v) {
            return static_cast<int64_t>(static_cast<int32_t>(std::clamp(v * 10000.0f, -2.0e9f, 2.0e9f)));
        };
        BiomeGrid grid;
        // Equal distances keep the previous site, so the search starts from it.
        const Site* nearest = nullptr;
        for (int qx = 0; qx < 4; ++qx) {
            for (int qz = 0; qz < 4; ++qz) {
                const auto climate = At(chunkX * 16 + qx * 4, chunkZ * 16 + qz * 4);
                const int64_t temperature = quantize(climate[0]), humidity = quantize(climate[1]);
                const auto distance = [&](const Site& s) {
                    const int64_t dt = temperature - s.temperature, dh = humidity - s.humidity;
                    return dt * dt + dh * dh + static_cast<int64_t>(s.offset) * s.offset;
                };
                int64_t best = nearest ? distance(*nearest) : INT64_MAX;
                for (const Site& s : sites) {
                    if (const int64_t d = distance(s); d < best) {
                        best = d;
                        nearest = &s;
                    }
                }
                grid.quarts[static_cast<size_t>(qx * 4 + qz)] = nearest->biome;
            }
        }
        return grid;
    }

    int TableIndex(Biome biome) {
        static const std::array<int, 5> indices = {
            GeneratorBiomeIndex("nether_wastes"), GeneratorBiomeIndex("soul_sand_valley"),
            GeneratorBiomeIndex("crimson_forest"), GeneratorBiomeIndex("warped_forest"),
            GeneratorBiomeIndex("basalt_deltas")};
        return indices[static_cast<size_t>(biome)];
    }
}
