// Legacy Bedrock Nether density, bedrock layers and built-in decoration.
// Neighbouring feature origins are replayed for cross-chunk placement.
#include "world/level/levelgen/vanilla/NetherGen.hpp"
#include "world/level/levelgen/bedrock/OverworldNoise.hpp"
#include "world/level/levelgen/bedrock/Surface.hpp"

#include <algorithm>
#include <numbers>
#include <unordered_map>

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/level/levelgen/vanilla/JavaRandom.hpp"

#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace perlin::server::vanilla {
    LegacyDimensionOctave::LegacyDimensionOctave(bedrock::MersenneTwister& random, bool reverseOrigin) {
        for (int i = 0; i < 3; ++i)
            origin[reverseOrigin ? 2 - i : i] = random.NextFloat() * 256.0f;
        for (int i = 0; i < 256; ++i)
            perm[i] = i;
        for (int i = 0; i < 256; ++i)
            std::swap(perm[i], perm[i + random.NextInt(256 - i)]);
        for (int i = 0; i < 256; ++i)
            perm[i + 256] = perm[i];
    }

    float LegacyDimensionOctave::Sample(float x, float y, float z) const {
        x += origin[0];
        y += origin[1];
        z += origin[2];
        const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
        const int xi = static_cast<int>(std::fmod(fx, 256.0f)) & 255;
        const int yi = static_cast<int>(std::fmod(fy, 256.0f)) & 255;
        const int zi = static_cast<int>(std::fmod(fz, 256.0f)) & 255;
        x -= fx;
        y -= fy;
        z -= fz;
        const int a = perm[xi] + yi, b = perm[xi + 1] + yi;
        auto g = [&](int xo, int yo, int zo) {
            return bedrock::Gradient(perm[perm[(xo ? b : a) + yo] + zi + zo], x - xo, y - yo, z - zo);
        };
        const float u = bedrock::Fade(x), v = bedrock::Fade(y), w = bedrock::Fade(z);
        auto plane = [&](int zo) {
            return bedrock::Lerp(v, bedrock::Lerp(u, g(0, 0, zo), g(1, 0, zo)),
                                 bedrock::Lerp(u, g(0, 1, zo), g(1, 1, zo)));
        };
        return bedrock::Lerp(w, plane(0), plane(1));
    }

    void LegacyDimensionOctave::Add(std::span<float> out, int width, int height, int cx, int cz,
                                    float horizontal, float vertical, float frequency) const {
        const float xs = horizontal * frequency, ys = vertical * frequency;
        // Retain the old improved-noise column cache: the four X/Z gradients are
        // recomputed when entering a new permutation cell in Y, and otherwise reused.
        size_t index = 0;
        for (int x = 0; x < width; ++x)
            for (int z = 0; z < width; ++z) {
                const float px =
                    static_cast<float>(static_cast<int64_t>(cx) * (width - 1) + x) * xs + origin[0];
                const float pz =
                    static_cast<float>(static_cast<int64_t>(cz) * (width - 1) + z) * xs + origin[2];
                // Reduce the integer part in floating point to avoid an overflowing int conversion
                // in distant chunks. The permutation itself is periodic with period 256.
                const float fx0 = std::floor(px), fz0 = std::floor(pz);
                const int ix = static_cast<int>(std::fmod(fx0, 256.0f)) & 255;
                const int iz = static_cast<int>(std::fmod(fz0, 256.0f)) & 255;
                const float fx = px - fx0, fz = pz - fz0;
                const float u = bedrock::Fade(fx), w = bedrock::Fade(fz);
                int previous = -1;
                std::array<float, 4> cached{};
                for (int y = 0; y < height; ++y) {
                    const float py = static_cast<float>(y) * ys + origin[1];
                    const float floorY = std::floor(py), fy = py - floorY;
                    const int iy = static_cast<int>(floorY) & 255;
                    // The legacy dimension sampler uses the full fractional Y
                    // coordinate when evaluating the cached gradients. Reducing it
                    // modulo the octave step distorts low-frequency terrain.
                    const float gy = fy;
                    if (y == 0 || iy != previous) {
                        const int a = perm[ix] + iy, b = perm[ix + 1] + iy;
                        auto gradient = [&](int xo, int yo, int zo) {
                            const int h = perm[perm[(xo ? b : a) + yo] + iz + zo];
                            return bedrock::Gradient(h, fx - xo, gy - yo, fz - zo);
                        };
                        for (int zo = 0; zo < 2; ++zo)
                            for (int yo = 0; yo < 2; ++yo)
                                cached[zo * 2 + yo] =
                                    bedrock::Lerp(u, gradient(0, yo, zo), gradient(1, yo, zo));
                        previous = iy;
                    }
                    const float v = bedrock::Fade(fy);
                    out[index++] += bedrock::Lerp(w, bedrock::Lerp(v, cached[0], cached[1]),
                                                  bedrock::Lerp(v, cached[2], cached[3])) /
                                    frequency;
                }
            }
    }

    LegacyNetherDensity::LegacyNetherDensity(int64_t worldSeed) : seed(worldSeed) {
        bedrock::MersenneTwister random(static_cast<uint32_t>(seed));
        for (int i = 0; i < 16; ++i)
            minimum.emplace_back(random);
        for (int i = 0; i < 16; ++i)
            maximum.emplace_back(random);
        for (int i = 0; i < 8; ++i)
            blend.emplace_back(random);
    }

    LegacyNetherDensity::Grid LegacyNetherDensity::Corners(int cx, int cz) const {
        Grid low{}, high{}, main{};
        constexpr float horizontal = 684.412f, vertical = 2053.236f;
        float frequency = 1.0f;
        for (int i = 0; i < 16; ++i, frequency *= 0.5f) {
            minimum[i].Add(low, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            maximum[i].Add(high, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            if (i < 8)
                blend[i].Add(main, kGridWidth, kGridHeight, cx, cz, horizontal / 80.0f, vertical / 60.0f,
                             frequency);
        }
        for (int x = 0; x < kGridWidth; ++x)
            for (int z = 0; z < kGridWidth; ++z)
                for (int y = 0; y < kGridHeight; ++y) {
                    const size_t i = static_cast<size_t>((x * kGridWidth + z) * kGridHeight + y);
                    const float mix = std::clamp((main[i] / 10.0f + 1.0f) * 0.5f, 0.0f, 1.0f);
                    float d = bedrock::Lerp(mix, low[i] / 512.0f, high[i] / 512.0f);
                    // The old Nether shapes the floor/roof with the six-period cosine profile.
                    float adjust =
                        std::cos(static_cast<float>(y) * std::numbers::pi_v<float> * 6.0f / 17.0f) * 2.0f;
                    const float edge = static_cast<float>(std::min(y, 16 - y));
                    if (edge < 4.0f) {
                        const float e = 4.0f - edge;
                        adjust -= e * e * e * 10.0f;
                    }
                    d -= adjust;
                    if (y > 13)
                        d = bedrock::Lerp(static_cast<float>(y - 13) / 3.0f, d, -10.0f);
                    low[i] = d;
                }
        return low;
    }

    void LegacyNetherDensity::Fill(int cx, int cz, std::span<float> out) const {
        if (out.size() < 16 * 16 * 128)
            return;
        const Grid grid = Corners(cx, cz);
        const auto at = [&](int x, int z, int y) {
            return grid[(x * kGridWidth + z) * kGridHeight + y];
        };
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 128; ++y) {
                    const int a = x / 4, b = z / 4, c = y / 8;
                    const float dx = static_cast<float>(x % 4) / 4.0f, dz = static_cast<float>(z % 4) / 4.0f,
                                dy = static_cast<float>(y % 8) / 8.0f;
                    const auto plane = [&](int t) {
                        return bedrock::Lerp(dz, bedrock::Lerp(dx, at(a, b, t), at(a + 1, b, t)),
                                             bedrock::Lerp(dx, at(a, b + 1, t), at(a + 1, b + 1, t)));
                    };
                    out[(x * 16 + z) * 128 + y] = bedrock::Lerp(dy, plane(c), plane(c + 1));
                }
    }

    float LegacyNetherDensity::At(int x, int y, int z) const {
        if (y < 0 || y >= 128)
            return -1.0f;
        struct Cache {
            bool valid = false;
            int64_t seed = 0;
            int cx = 0, cz = 0;
            std::array<float, 16 * 16 * 128> values{};
        };
        thread_local Cache cache;
        const int cx = x >> 4, cz = z >> 4;
        if (!cache.valid || cache.seed != seed || cache.cx != cx || cache.cz != cz) {
            Fill(cx, cz, cache.values);
            cache.valid = true;
            cache.seed = seed;
            cache.cx = cx;
            cache.cz = cz;
        }
        return cache.values[((x & 15) * 16 + (z & 15)) * 128 + y];
    }

    LegacyEndDensity::LegacyEndDensity(int64_t worldSeed) : seed(worldSeed) {
        bedrock::MersenneTwister random(static_cast<uint32_t>(seed));
        for (int i = 0; i < 16; ++i)
            minimum.emplace_back(random);
        for (int i = 0; i < 16; ++i)
            maximum.emplace_back(random);
        for (int i = 0; i < 8; ++i)
            blend.emplace_back(random);
        islands = std::make_shared<bedrock::SurfaceSimplex>(random, false);
    }

    float LegacyEndDensity::IslandHeight(int cellX, int cellZ) const {
        const int cx = cellX >> 1, cz = cellZ >> 1;
        const int sx = cellX - cx * 2, sz = cellZ - cz * 2;
        const float x = static_cast<float>(cellX), z = static_cast<float>(cellZ);
        float result = std::clamp(100.0f - std::sqrt(x * x + z * z) * 8.0f, -100.0f, 80.0f);
        for (int dx = -12; dx <= 12; ++dx)
            for (int dz = -12; dz <= 12; ++dz) {
                const int64_t tx = static_cast<int64_t>(cx) + dx, tz = static_cast<int64_t>(cz) + dz;
                if (tx * tx + tz * tz <= 4096 ||
                    islands->Sample2d(static_cast<float>(tx), static_cast<float>(tz)) >= -0.9f)
                    continue;
                const float size = static_cast<float>((std::abs(tx) * 3439 + std::abs(tz) * 147) % 13 + 9);
                const float px = static_cast<float>(sx - dx * 2), pz = static_cast<float>(sz - dz * 2);
                result = std::max(result,
                                  std::clamp(100.0f - std::sqrt(px * px + pz * pz) * size, -100.0f, 80.0f));
            }
        return result;
    }

    LegacyEndDensity::Grid LegacyEndDensity::Corners(int cx, int cz) const {
        Grid low{}, high{}, main{};
        // The legacy End grid uses 8 x 4 x 8 cells. Scale and octave
        // initialization follow the BDS 1.26.66.1 End generator.
        constexpr float horizontal = 1368.824f, vertical = 684.412f;
        float frequency = 1.0f;
        for (int i = 0; i < 16; ++i, frequency *= 0.5f) {
            minimum[i].Add(low, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            maximum[i].Add(high, kGridWidth, kGridHeight, cx, cz, horizontal, vertical, frequency);
            if (i < 8)
                blend[i].Add(main, kGridWidth, kGridHeight, cx, cz, horizontal / 80.0f, vertical / 160.0f,
                             frequency);
        }
        for (int x = 0; x < kGridWidth; ++x)
            for (int z = 0; z < kGridWidth; ++z) {
                const float island = IslandHeight(cx * 2 + x, cz * 2 + z);
                for (int y = 0; y < kGridHeight; ++y) {
                    const size_t i = static_cast<size_t>((x * kGridWidth + z) * kGridHeight + y);
                    const float mix = std::clamp((main[i] / 10.0f + 1.0f) * 0.5f, 0.0f, 1.0f);
                    float d = bedrock::Lerp(mix, low[i] / 512.0f, high[i] / 512.0f) + island - 8.0f;
                    if (y > 14)
                        d = bedrock::Lerp(std::clamp((y - 14) / 64.0f, 0.0f, 1.0f), d, -3000.0f);
                    if (y < 8)
                        d = bedrock::Lerp(std::clamp((8 - y) / 7.0f, 0.0f, 1.0f), d, -30.0f);
                    low[i] = d;
                }
            }
        return low;
    }

    void LegacyEndDensity::Fill(int cx, int cz, std::span<float> out) const {
        if (out.size() < 16 * 16 * 128)
            return;
        const Grid grid = Corners(cx, cz);
        const auto at = [&](int x, int z, int y) {
            return grid[(x * kGridWidth + z) * kGridHeight + y];
        };
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 128; ++y) {
                    const int a = x / 8, b = z / 8, c = y / 4;
                    const float dx = (x % 8) / 8.0f, dz = (z % 8) / 8.0f, dy = (y % 4) / 4.0f;
                    const auto plane = [&](int t) {
                        return bedrock::Lerp(dz, bedrock::Lerp(dx, at(a, b, t), at(a + 1, b, t)),
                                             bedrock::Lerp(dx, at(a, b + 1, t), at(a + 1, b + 1, t)));
                    };
                    out[(x * 16 + z) * 128 + y] = bedrock::Lerp(dy, plane(c), plane(c + 1));
                }
    }

    float LegacyEndDensity::At(int x, int y, int z) const {
        if (y < 0 || y >= 128)
            return -1.0f;
        struct Cache {
            bool valid = false;
            int64_t seed = 0;
            int cx = 0, cz = 0;
            std::array<float, 16 * 16 * 128> values{};
        };
        thread_local Cache cache;
        const int cx = x >> 4, cz = z >> 4;
        if (!cache.valid || cache.seed != seed || cache.cx != cx || cache.cz != cz) {
            Fill(cx, cz, cache.values);
            cache.valid = true;
            cache.seed = seed;
            cache.cx = cx;
            cache.cz = cz;
        }
        return cache.values[((x & 15) * 16 + (z & 15)) * 128 + y];
    }

    LegacyNetherClimate::LegacyNetherClimate(int64_t seed) {
        for (size_t i = 0; i < fields.size(); ++i) {
            bedrock::MersenneTwister random(static_cast<uint32_t>(seed) + static_cast<uint32_t>(i));
            for (int octave = 0; octave < 4; ++octave)
                fields[i].emplace_back(random);
        }
    }

    std::array<float, 2> LegacyNetherClimate::At(int x, int z) const {
        auto sample = [](const LegacyDimensionOctave& octave, float x, float z) {
            x += octave.origin[0];
            z += octave.origin[2];
            const float y = octave.origin[1];
            const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
            const int xi = static_cast<int>(std::fmod(fx, 256.0f)) & 255;
            const int yi = static_cast<int>(fy) & 255;
            const int zi = static_cast<int>(std::fmod(fz, 256.0f)) & 255;
            x -= fx;
            z -= fz;
            const float ty = y - fy;
            const auto& p = octave.perm;
            const int a = p[xi] + yi, b = p[xi + 1] + yi;
            auto g = [&](int xo, int yo, int zo) {
                return bedrock::Gradient(p[p[(xo ? b : a) + yo] + zi + zo], x - xo, ty - yo, z - zo);
            };
            const float u = bedrock::Fade(x), v = bedrock::Fade(ty), w = bedrock::Fade(z);
            auto plane = [&](int zo) {
                return bedrock::Lerp(v, bedrock::Lerp(u, g(0, 0, zo), g(1, 0, zo)),
                                     bedrock::Lerp(u, g(0, 1, zo), g(1, 1, zo)));
            };
            return bedrock::Lerp(w, plane(0), plane(1));
        };
        std::array<float, 2> result{};
        for (size_t i = 0; i < fields.size(); ++i) {
            for (size_t j = 0; j < fields[i].size(); ++j) {
                const bool low = (j & 1) != 0;
                const float frequency = (low ? 1.0f : 2.0f) * (j >= 2 ? 1.0181268f : 1.0f) / 512.0f;
                result[i] +=
                    sample(fields[i][j], x * frequency, z * frequency) * (low ? 2.0f / 3.0f : 1.0f / 3.0f);
            }
            result[i] *= 1.1111111f;
        }
        return result;
    }

    bedrock::MersenneTwister NetherChunkRandom(int chunkX, int chunkZ) {
        // Unlike the Overworld surface pass, the Nether uses the full large
        // coordinate constants. Truncate only after the unsigned multiply/add.
        const uint32_t chunkSeed =
            static_cast<uint32_t>(static_cast<uint64_t>(static_cast<int64_t>(chunkX)) * 341873128712ull +
                                  static_cast<uint64_t>(static_cast<int64_t>(chunkZ)) * 132897987541ull);
        return bedrock::MersenneTwister(chunkSeed);
    }

    NetherBedrockLayers NetherBedrock(int chunkX, int chunkZ) {
        NetherBedrockLayers layers;
        auto random = NetherChunkRandom(chunkX, chunkZ);
        for (auto& v : layers.floor)
            v = static_cast<uint8_t>(2 + random.NextInt(4));
        for (auto& v : layers.roof)
            v = static_cast<uint8_t>(1 + random.NextInt(5));
        return layers;
    }

    void ApplyNetherForestSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                                  uint16_t foundation, uint16_t lava, uint16_t top, uint8_t roofThickness) {
        for (int y = 0; y < 128; ++y) {
            const bool roof = y == 127 - static_cast<int>(roofThickness);
            const bool floor =
                y + 1 < 128 && (substrate[y + 1] == BlockRegistry::kAir || substrate[y + 1] == lava);
            out[y] = substrate[y] == foundation && (roof || floor) ? top : substrate[y];
        }
    }

    void ApplyNetherCappedSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                                  uint16_t foundation, uint16_t floor, uint16_t ceiling, int floorDepth,
                                  int ceilingDepth, bool beach, uint16_t gravel, int seaLevel) {
        // Read transitions only from the density substrate, never from a
        // previously replaced cell. A build limit alone is not an opening.
        std::copy(substrate.begin(), substrate.end(), out.begin());
        for (int y = 1; y < 128; ++y) {
            if (substrate[y] == foundation && substrate[y - 1] != foundation) {
                for (int d = 0; d < ceilingDepth && y + d < 128 && substrate[y + d] == foundation; ++d)
                    out[y + d] = ceiling;
            } else if (substrate[y] != foundation && substrate[y - 1] == foundation) {
                for (int d = 1; d <= floorDepth && y - d >= 0 && substrate[y - d] == foundation; ++d)
                    out[y - d] = beach && y - d >= seaLevel - 5 && y - d <= seaLevel ? gravel : floor;
            }
        }
    }

    namespace {
        uint16_t B(const char* name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        }

        int BiomeIndex(const char* java) {
            for (int i = 0; i < kBiomeCount; i++)
                if (std::string(kBiomes[i].java) == java)
                    return i;
            return -1;
        }

        int64_t DecorationSeed(int64_t seed, int minX, int minZ) {
            WorldRandom r = WorldRandom::Legacy(seed);
            const int64_t a = static_cast<int64_t>(r.NextLong() | 1),
                          b = static_cast<int64_t>(r.NextLong() | 1);
            return static_cast<int64_t>(
                (static_cast<uint64_t>(static_cast<int64_t>(minX)) * static_cast<uint64_t>(a) +
                 static_cast<uint64_t>(static_cast<int64_t>(minZ)) * static_cast<uint64_t>(b)) ^
                static_cast<uint64_t>(seed));
        }

        struct Ids {
            uint16_t netherrack, glowstone, fire, soulFire, quartz, gold, magma, debris, gravel, blackstone,
                soulSand, soulSoil, lava, brownMushroom, redMushroom, crimsonNylium, warpedNylium,
                crimsonStem, warpedStem, wartBlock, warpedWart, shroomlight, crimsonRoots, warpedRoots,
                sprouts, crimsonFungus, warpedFungus, weepingVines, twistingVines, basalt, bedrock;
            Ids() {
                netherrack = B("minecraft:netherrack");
                glowstone = B("minecraft:glowstone");
                fire = B("minecraft:fire");
                soulFire = B("minecraft:soul_fire");
                quartz = B("minecraft:quartz_ore");
                gold = B("minecraft:nether_gold_ore");
                magma = B("minecraft:magma");
                debris = B("minecraft:ancient_debris");
                gravel = B("minecraft:gravel");
                blackstone = B("minecraft:blackstone");
                soulSand = B("minecraft:soul_sand");
                soulSoil = B("minecraft:soul_soil");
                lava = B("minecraft:lava");
                brownMushroom = B("minecraft:brown_mushroom");
                redMushroom = B("minecraft:red_mushroom");
                crimsonNylium = B("minecraft:crimson_nylium");
                warpedNylium = B("minecraft:warped_nylium");
                crimsonStem = B("minecraft:crimson_stem");
                warpedStem = B("minecraft:warped_stem");
                wartBlock = B("minecraft:nether_wart_block");
                warpedWart = B("minecraft:warped_wart_block");
                shroomlight = B("minecraft:shroomlight");
                crimsonRoots = B("minecraft:crimson_roots");
                warpedRoots = B("minecraft:warped_roots");
                sprouts = B("minecraft:nether_sprouts");
                crimsonFungus = B("minecraft:crimson_fungus");
                warpedFungus = B("minecraft:warped_fungus");
                weepingVines = B("minecraft:weeping_vines");
                twistingVines = B("minecraft:twisting_vines");
                basalt = B("minecraft:basalt");
                bedrock = B("minecraft:bedrock");
            }
        };
        const Ids& I() {
            static const Ids ids;
            return ids;
        }

        struct View {
            int chunkX, chunkZ;
            const ChunkColumn* const* region;
            ChunkColumn& out;
            uint16_t Get(int x, int y, int z) const {
                if (y < 0 || y > 127)
                    return I().bedrock;
                const int dx = (x >> 4) - chunkX, dz = (z >> 4) - chunkZ;
                if (dx == 0 && dz == 0)
                    return out.Get(x & 15, y, z & 15);
                if (dx < -kDecorationReach || dx > kDecorationReach || dz < -kDecorationReach ||
                    dz > kDecorationReach)
                    return I().netherrack;
                const ChunkColumn* c = region[DecorationSlot(dx, dz)];
                return c ? c->Get(x & 15, y, z & 15) : I().netherrack;
            }
            void Set(int x, int y, int z, uint16_t block) {
                if ((x >> 4) == chunkX && (z >> 4) == chunkZ && y > 0 && y < 127)
                    out.Set(x & 15, y, z & 15, block);
            }
            bool Air(int x, int y, int z) const {
                return Get(x, y, z) == BlockRegistry::kAir;
            }
            int BiomeAt(int x, int y, int z) const {
                const int dx = (x >> 4) - chunkX, dz = (z >> 4) - chunkZ;
                const ChunkColumn* c =
                    dx == 0 && dz == 0 ? &out
                    : (std::abs(dx) <= kDecorationReach && std::abs(dz) <= kDecorationReach)
                        ? region[DecorationSlot(dx, dz)]
                        : nullptr;
                if (!c)
                    return -1;
                return c->HasQuartBiomes() ? c->QuartBiome((x & 15) >> 2, ((y - kMinY) >> 2), (z & 15) >> 2)
                                           : c->GenBiome(x & 15, z & 15);
            }
        };

        // The supplied BDS pack declares this rule explicitly: twelve size-12
        // veins, z/y/x uniform scatter, restricted to the soul sand valley.
        // Use the same native rule seed and vein geometry as the Overworld
        // decorator instead of the Java-like shared ore stream.
        void NativeSoulSand(View& v, int64_t seed, int soulValley) {
            const uint32_t levelSeed = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
            const auto multipliers = bedrock::LargeFeatureMultipliers(levelSeed);
            constexpr int count = 12;
            constexpr float pi = 3.1415927410125732f, angleScale = 10430.3779296875f;
            static const auto sine = [] {
                std::array<float, 65536> values{};
                for (size_t i = 0; i < values.size(); ++i)
                    values[i] = static_cast<float>(std::sin(i * (6.28318530717958647692 / 65536.0)));
                return values;
            }();
            for (int oz = -2; oz <= 1; ++oz)
                for (int ox = -2; ox <= 1; ++ox) {
                    const int cx = v.chunkX + ox, cz = v.chunkZ + oz;
                    const uint32_t ruleSeed = bedrock::FeatureRuleSeed(
                        bedrock::DecorationSeed(levelSeed, multipliers, cx, cz),
                        bedrock::FeatureRuleHash("minecraft:nether_soul_sand_underground_feature_rules"));
                    bedrock::MersenneTwister scatter(ruleSeed), shape(ruleSeed);
                    for (int n = 0; n < count; ++n) {
                        const int z = cz * 16 + scatter.NextInt(16);
                        const int y = scatter.NextInt(32);
                        const int x = cx * 16 + scatter.NextInt(16);
                        if (v.BiomeAt(x, y, z) != soulValley)
                            continue;
                        const float angle = shape.NextFloat() * pi * angleScale, spread = count * 0.125f;
                        const float dx = sine[static_cast<uint16_t>(static_cast<int>(angle))] * spread;
                        const float dz =
                            sine[static_cast<uint16_t>(static_cast<int>(angle + 16384.0f))] * spread;
                        const float x0 = (dx + 8.0f) + x, x1 = (8.0f - dx) + x, z0 = (dz + 8.0f) + z,
                                    z1 = (8.0f - dz) + z;
                        const float y0 = (shape.NextInt(3) - 2) + y, y1 = (shape.NextInt(3) - 2) + y;
                        for (int i = 0; i < count; ++i) {
                            const float step = 1.0f / count;
                            const float sx = x0 + ((x1 - x0) * i) * step, sy = y0 + ((y1 - y0) * i) * step,
                                        sz = z0 + ((z1 - z0) * i) * step;
                            const float angle2 = (i * (step * pi)) * angleScale;
                            const float rad =
                                ((sine[static_cast<uint16_t>(static_cast<int>(angle2))] + 1.0f) *
                                     (shape.NextFloat() * count * 0.0625f) +
                                 1.0f) *
                                0.5f;
                            const float rr = rad * rad;
                            for (int bx = std::max(v.chunkX * 16, static_cast<int>(std::floor(sx - rad)));
                                 bx <= std::min(v.chunkX * 16 + 15, static_cast<int>(std::floor(sx + rad)));
                                 ++bx)
                                for (int by = std::max(1, static_cast<int>(std::floor(sy - rad)));
                                     by <= std::min(126, static_cast<int>(std::floor(sy + rad))); ++by)
                                    for (int bz =
                                             std::max(v.chunkZ * 16, static_cast<int>(std::floor(sz - rad)));
                                         bz <=
                                         std::min(v.chunkZ * 16 + 15, static_cast<int>(std::floor(sz + rad)));
                                         ++bz) {
                                        const float a = bx + 0.5f - sx, b = by + 0.5f - sy,
                                                    c = bz + 0.5f - sz;
                                        if (a * a + b * b + c * c < rr && v.Get(bx, by, bz) == I().netherrack)
                                            v.Set(bx, by, bz, I().soulSand);
                                    }
                        }
                    }
                }
        }

        // RandomPatch of a simple block: `tries` attempts spread around the position.
        template <class F>
        void Patch(View& v, WorldRandom& r, int x, int y, int z, int tries, int xz, int yy, F&& place) {
            for (int i = 0; i < tries; i++) {
                const int px = x + r.NextInt(xz + 1) - r.NextInt(xz + 1),
                          py = y + r.NextInt(yy + 1) - r.NextInt(yy + 1),
                          pz = z + r.NextInt(xz + 1) - r.NextInt(xz + 1);
                place(px, py, pz);
            }
        }

        // SpringFeature (lava): a source in rock with exactly one open side (open) or none (closed).
        template <class V> void Spring(V& v, int x, int y, int z, bool closed) {
            if (v.Get(x, y + 1, z) != I().netherrack || v.Get(x, y, z) != I().netherrack && !v.Air(x, y, z))
                return;
            int rock = 0, air = 0;
            static constexpr int kSides[5][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}};
            for (const auto& d : kSides) {
                const uint16_t n = v.Get(x + d[0], y + d[1], z + d[2]);
                rock += n == I().netherrack;
                air += n == BlockRegistry::kAir;
            }
            if (closed ? (rock == 5) : (rock == 4 && air == 1))
                v.Set(x, y, z, I().lava);
        }

        // Replay each source chunk against a private overlay. Shape draws and
        // placement eligibility must not depend on which destination is being
        // generated or which neighbouring chunks are already loaded.
        struct NativeNetherView {
            View& v;
            std::unordered_map<uint32_t, uint16_t> changes;
            bool Inside(int x, int y, int z) const {
                return y > 0 && y < 127 && std::abs((x >> 4) - v.chunkX) <= kDecorationReach &&
                       std::abs((z >> 4) - v.chunkZ) <= kDecorationReach;
            }
            uint32_t Key(int x, int y, int z) const {
                constexpr int reach = kDecorationReach * 16, width = kDecorationSide * 16;
                return (static_cast<uint32_t>(x - v.chunkX * 16 + reach) * width +
                        static_cast<uint32_t>(z - v.chunkZ * 16 + reach)) *
                           128 +
                       static_cast<uint32_t>(y);
            }
            uint16_t Get(int x, int y, int z) const {
                if (y < 0 || y >= 128)
                    return I().bedrock;
                const int dx = (x >> 4) - v.chunkX, dz = (z >> 4) - v.chunkZ;
                if (std::abs(dx) > kDecorationReach || std::abs(dz) > kDecorationReach)
                    return I().netherrack;
                if (auto i = changes.find(Key(x, y, z)); i != changes.end())
                    return i->second;
                const auto* c = v.region[DecorationSlot(dx, dz)];
                return c ? c->Get(x & 15, y, z & 15) : v.Get(x, y, z);
            }
            bool Air(int x, int y, int z) const {
                return Get(x, y, z) == BlockRegistry::kAir;
            }
            void Set(int x, int y, int z, uint16_t block) {
                if (!Inside(x, y, z))
                    return;
                const auto old = Get(x, y, z);
                if (old == block)
                    return;
                changes[Key(x, y, z)] = block;
                // Do not overwrite already placed structures or other origins'
                // ore veins with a replay based on the undecorated substrate.
                if ((x >> 4) == v.chunkX && (z >> 4) == v.chunkZ && v.out.Get(x & 15, y, z & 15) == old)
                    v.Set(x, y, z, block);
            }
        };

        void NativeNetherOre(NativeNetherView& v, bedrock::MersenneTwister& r, int x, int y, int z, int count,
                             uint16_t block) {
            constexpr float pi = 3.1415927410125732f, angleScale = 10430.3779296875f;
            static const auto sine = [] {
                std::array<float, 65536> t{};
                for (size_t i = 0; i < t.size(); ++i)
                    t[i] = static_cast<float>(std::sin(i * (6.28318530717958647692 / 65536.0)));
                return t;
            }();
            const float angle = r.NextFloat() * pi * angleScale, spread = count * 0.125f;
            const float dx = sine[static_cast<uint16_t>(static_cast<int>(angle))] * spread;
            const float dz = sine[static_cast<uint16_t>(static_cast<int>(angle + 16384.0f))] * spread;
            const float x0 = (dx + 8.0f) + x, x1 = (8.0f - dx) + x, z0 = (dz + 8.0f) + z,
                        z1 = (8.0f - dz) + z;
            const float y0 = (r.NextInt(3) - 2) + y, y1 = (r.NextInt(3) - 2) + y;
            const float step = 1.0f / count;
            for (int i = 0; i < count; ++i) {
                const float sx = x0 + ((x1 - x0) * i) * step, sy = y0 + ((y1 - y0) * i) * step,
                            sz = z0 + ((z1 - z0) * i) * step;
                const float a = (i * (step * pi)) * angleScale;
                const float rad = ((sine[static_cast<uint16_t>(static_cast<int>(a))] + 1.0f) *
                                       (r.NextFloat() * count * 0.0625f) +
                                   1.0f) *
                                  0.5f;
                const float rr = rad * rad;
                for (int bx = static_cast<int>(std::floor(sx - rad)); bx <= sx + rad; ++bx)
                    for (int by = static_cast<int>(std::floor(sy - rad)); by <= sy + rad; ++by)
                        for (int bz = static_cast<int>(std::floor(sz - rad)); bz <= sz + rad; ++bz) {
                            const float a = bx + 0.5f - sx, b = by + 0.5f - sy, c = bz + 0.5f - sz;
                            if (a * a + b * b + c * c < rr && v.Get(bx, by, bz) == I().netherrack)
                                v.Set(bx, by, bz, block);
                        }
            }
        }

        void NativeNetherFeatures(View& v, int64_t seed) {
            const auto& id = I();
            using F = NetherLegacyFeature;
            static constexpr int neighbours[6][3] = {{1, 0, 0},  {-1, 0, 0}, {0, 1, 0},
                                                     {0, -1, 0}, {0, 0, 1},  {0, 0, -1}};
            // All built-in scatter/shape footprints lie within the source
            // chunk and its positive-X/Z neighbours (offset 8 with reach <8).
            for (int oz = -1; oz <= 0; ++oz)
                for (int ox = -1; ox <= 0; ++ox) {
                    NativeNetherView local{v, {}};
                    NetherLegacyFeatureSchedule(
                        seed, v.chunkX + ox, v.chunkZ + oz,
                        [&](F kind, int x, int y, int z, int size, bedrock::MersenneTwister& r) {
                            auto difference = [&](int bound) {
                                const int a = r.NextInt(bound);
                                return a - r.NextInt(bound);
                            };
                            if (kind == F::OpenSpring || kind == F::ClosedSpring) {
                                Spring(local, x, y, z, kind == F::ClosedSpring);
                                return;
                            }
                            if (kind == F::Glowstone) {
                                const auto above = local.Get(x, y + 1, z);
                                if (!local.Air(x, y, z) ||
                                    (above != id.netherrack && above != id.basalt && above != id.blackstone))
                                    return;
                                local.Set(x, y, z, id.glowstone);
                                for (int i = 0; i < 1500; ++i) {
                                    const int pz = z + difference(8), py = y - r.NextInt(12),
                                              px = x + difference(8);
                                    if (!local.Air(px, py, pz))
                                        continue;
                                    int count = 0;
                                    for (const auto& d : neighbours)
                                        count += local.Get(px + d[0], py + d[1], pz + d[2]) == id.glowstone;
                                    if (count == 1)
                                        local.Set(px, py, pz, id.glowstone);
                                }
                                return;
                            }
                            if (kind == F::Fire || kind == F::BrownMushroom || kind == F::RedMushroom) {
                                for (int i = 0; i < 64; ++i) {
                                    const int pz = z + difference(8), py = y + difference(4),
                                              px = x + difference(8);
                                    if (!local.Air(px, py, pz))
                                        continue;
                                    const auto below = local.Get(px, py - 1, pz);
                                    if (kind == F::Fire) {
                                        if (below == id.netherrack)
                                            local.Set(px, py, pz, id.fire);
                                        else if (below == id.soulSoil || below == id.soulSand)
                                            local.Set(px, py, pz, id.soulFire);
                                    } else if (below == id.netherrack || below == id.crimsonNylium ||
                                               below == id.warpedNylium || below == id.soulSoil)
                                        local.Set(px, py, pz,
                                                  kind == F::BrownMushroom ? id.brownMushroom
                                                                           : id.redMushroom);
                                }
                                return;
                            }
                            const uint16_t block = kind == F::Gold     ? id.gold
                                                   : kind == F::Quartz ? id.quartz
                                                   : kind == F::Magma  ? id.magma
                                                   : kind == F::Gravel ? id.gravel
                                                                       : id.blackstone;
                            NativeNetherOre(local, r, x, y, z, size, block);
                        });
                }
        }

        void NativeAncientDebris(View& v, int64_t seed, int soulValley) {
            const auto& id = I();
            constexpr int sides[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
            // Random walks can cross either side of a source chunk. Replay
            // each source once; the eligibility pass never mutates raw chunks.
            for (int oz = -1; oz <= 1; ++oz)
                for (int ox = -1; ox <= 1; ++ox) {
                    const int cx = v.chunkX + ox, cz = v.chunkZ + oz;
                    NativeNetherView local{v, {}};
                    // The observed biome call consumes one word for ordinary
                    // chunks and two for soul valleys. Mixed biome dispatch is
                    // still approximate; use the same center-biome sample here.
                    const int draws = v.BiomeAt(cx * 16 + 8, 64, cz * 16 + 8) == soulValley ? 2 : 1;
                    NetherDebrisSchedule(seed, cx, cz, draws, [&](const NetherDebrisCluster& c) {
                        for (int i = 0; i < c.count; ++i) {
                            const auto [x, y, z] = c.candidates[i];
                            const auto old = local.Get(x, y, z);
                            if (old != id.netherrack && old != id.basalt && old != id.blackstone)
                                continue;
                            bool exposed = false;
                            for (const auto& d : sides)
                                exposed |= local.Air(x + d[0], y + d[1], z + d[2]);
                            if (!exposed)
                                local.Set(x, y, z, id.debris);
                        }
                    });
                }
        }

        // HugeFungusFeature: a stem of 4 to 13 blocks (some double width) with a cap of wart blocks
        // and shroomlights.
        void HugeFungus(View& v, bedrock::MersenneTwister& r, int x, int y, int z, bool warped) {
            const uint16_t nylium = warped ? I().warpedNylium : I().crimsonNylium;
            int height = 4 + r.NextInt(10);
            if (r.NextInt(12) == 0)
                height *= 2;
            if (y + height + 1 >= 127)
                return;
            // Native fungus placement searches downward from the scattered
            // height, aborting at liquid; the stem grows on a nylium surface.
            while (y > 0) {
                const auto below = v.Get(x, y - 1, z), here = v.Get(x, y, z);
                if (below == I().lava || here == I().lava)
                    return;
                if (below == nylium && v.Air(x, y, z))
                    break;
                --y;
            }
            if (y <= 0)
                return;
            const bool thick = r.NextFloat() < 0.06f;
            const uint16_t stem = warped ? I().warpedStem : I().crimsonStem;
            const uint16_t hat = warped ? I().warpedWart : I().wartBlock;
            const auto replaceable = [&](int px, int py, int pz) {
                const auto block = v.Get(px, py, pz);
                return block == BlockRegistry::kAir || block == I().crimsonRoots ||
                       block == I().warpedRoots || block == I().sprouts || block == I().crimsonFungus ||
                       block == I().warpedFungus;
            };
            const int radius = thick ? 1 : 0;
            for (int dx = -radius; dx <= radius; ++dx)
                for (int dz = -radius; dz <= radius; ++dz) {
                    const bool corner = thick && std::abs(dx) == radius && std::abs(dz) == radius;
                    for (int h = 0; h < height; ++h)
                        if (replaceable(x + dx, y + h, z + dz) && (!corner || r.NextFloat() < 0.1f))
                            v.Set(x + dx, y + h, z + dz, stem);
                }
            // Reconstruct the distinct BDS cap underside, interior and exterior
            // placement paths. The cap height, not total stem height, controls
            // the wider lower layers. Remaining cross-chunk RNG and vine state
            // differences are tracked separately by the BDS fixture benchmark.
            const int capHeight = std::min(r.NextInt(1 + height / 3) + 5, height);
            const int capTop = y + height, capBottom = capTop - capHeight;
            const auto vines = [&](int px, int py, int pz, int chance) {
                if (warped || r.NextInt(chance) != 0 || !v.Air(px, py - 1, pz))
                    return;
                int len = r.NextInt(5);
                if (r.NextInt(6) == 0)
                    len *= 2;
                if (r.NextInt(5) == 0)
                    len = 1;
                for (int i = 0; i < len && v.Air(px, py - 1 - i, pz); ++i)
                    v.Set(px, py - 1 - i, pz, I().weepingVines);
            };
            for (int py = capBottom; py <= capTop; ++py) {
                int capRadius = py < capTop - r.NextInt(3) ? 2 : 1;
                if (capHeight >= 9 && py < capBottom + 4)
                    capRadius = 3;
                if (thick)
                    ++capRadius;
                for (int dx = -capRadius; dx <= capRadius; ++dx)
                    for (int dz = -capRadius; dz <= capRadius; ++dz) {
                        const int px = x + dx, pz = z + dz;
                        if (!replaceable(px, py, pz))
                            continue;
                        const bool edgeX = std::abs(dx) == capRadius, edgeZ = std::abs(dz) == capRadius;
                        const bool inner = !edgeX && !edgeZ && py != capTop;
                        if (py < capBottom + 3) {
                            if (inner)
                                continue;
                            if (v.Get(px, py - 1, pz) == hat)
                                v.Set(px, py, pz, hat);
                            else if (r.NextFloat() < 0.15f) {
                                v.Set(px, py, pz, hat);
                                vines(px, py, pz, 11);
                            }
                            continue;
                        }
                        if (inner) {
                            if (r.NextFloat() < 0.1f)
                                v.Set(px, py, pz, I().shroomlight);
                            else if (r.NextFloat() < 0.2f) {
                                v.Set(px, py, pz, hat);
                                vines(px, py, pz, 10);
                            }
                        } else {
                            const bool corner = edgeX && edgeZ;
                            if (r.NextFloat() < (corner ? 0.7f : 0.98f)) {
                                v.Set(px, py, pz, hat);
                                vines(px, py, pz, corner ? 12 : 14);
                            } else if (r.NextFloat() < 0.02f)
                                v.Set(px, py, pz, I().shroomlight);
                        }
                    }
            }
        }
    }

    void DecorateNether(int64_t seed, int chunkX, int chunkZ, const ChunkColumn* const region[],
                        ChunkColumn& out) {
        static const int wastes = BiomeIndex("nether_wastes"), crimson = BiomeIndex("crimson_forest"),
                         warped = BiomeIndex("warped_forest"), soulValley = BiomeIndex("soul_sand_valley"),
                         deltas = BiomeIndex("basalt_deltas");
        View v{chunkX, chunkZ, region, out};
        const Ids& id = I();
        NativeNetherFeatures(v, seed);
        NativeAncientDebris(v, seed, soulValley);
        for (int oz = -1; oz <= 1; oz++)
            for (int ox = -1; ox <= 1; ox++) {
                const int minX = (chunkX + ox) * 16, minZ = (chunkZ + oz) * 16;
                const int64_t decoration = DecorationSeed(seed, minX, minZ);
                const int biome = v.BiomeAt(minX + 8, 64, minZ + 8);
                int index = 0;
                const auto feature = [&](int step) {
                    return WorldRandom::Legacy(decoration + index++ + 10000ll * step);
                };
                const auto rand16 = [](WorldRandom& r) {
                    return r.NextInt(16);
                };

                // Keep the existing independent seed of the still-approximate
                // forest/delta vegetation pass until that pass is replaced.
                index = 4 + (biome == wastes || biome == soulValley ? 1 : 0);
                // Fungus forests: giant fungi and the existing vine stream.
                if (biome == crimson || biome == warped) {
                    WorldRandom r = feature(9);
                    const bool w = biome == warped;
                    // Preserve the initial legacy draw schedule for the still
                    // approximate vine generator. Small vegetation is handled
                    // by independent native-seeded rules below.
                    WorldRandom old = r;
                    for (int n = 0; n < 8; n++) {
                        const int x = minX + rand16(old), z = minZ + rand16(old);
                        (void)x;
                        (void)z;
                    }
                    const uint32_t level = static_cast<uint32_t>(seed);
                    const uint32_t ruleSeed = bedrock::FeatureRuleSeed(
                        bedrock::DecorationSeed(level, bedrock::LargeFeatureMultipliers(level), chunkX + ox,
                                                chunkZ + oz),
                        bedrock::FeatureRuleHash(w ? "minecraft:huge_warped_fungus_feature"
                                                   : "minecraft:huge_crimson_fungus_feature"));
                    bedrock::MersenneTwister scatter(ruleSeed), shape(ruleSeed);
                    for (int n = 0; n < 8; ++n) {
                        const int x = minX + scatter.NextInt(16), z = minZ + scatter.NextInt(16),
                                  y = scatter.NextInt(120);
                        if (v.BiomeAt(x, y, z) == biome)
                            HugeFungus(v, shape, x, y, z, w);
                    }
                    r = old;
                    // Consume the old patch draws, but do not place plants from
                    // this compatibility stream; those now have their own rules.
                    for (int n = 0; n < 6; ++n) {
                        const int x = minX + rand16(r), z = minZ + rand16(r), y = r.NextInt(128);
                        Patch(v, r, x, y, z, 64, 7, 3, [&](int px, int py, int pz) {
                            if (!v.Air(px, py, pz) ||
                                v.Get(px, py - 1, pz) != (w ? id.warpedNylium : id.crimsonNylium))
                                return;
                            (void)r.NextInt(w ? 3 : 4);
                        });
                    }
                    for (int n = 0; n < 10; n++) {
                        const int x = minX + rand16(r), z = minZ + rand16(r), y = r.NextInt(128);
                        if (w) {
                            if (v.Air(x, y, z) && v.Get(x, y - 1, z) == id.warpedNylium)
                                for (int k = 0; k < 1 + r.NextInt(8) && v.Air(x, y + k, z); k++)
                                    v.Set(x, y + k, z, id.twistingVines);
                        } else if (v.Air(x, y, z) && v.Get(x, y + 1, z) == id.netherrack) {
                            for (int k = 0; k < 1 + r.NextInt(8) && v.Air(x, y - k, z); k++)
                                v.Set(x, y - k, z, id.weepingVines);
                        }
                    }
                }
                // Basalt deltas: basalt columns rising from the floor.
                if (biome == deltas) {
                    WorldRandom r = feature(2);
                    for (int n = 0; n < 4; n++) {
                        const int x = minX + rand16(r), z = minZ + rand16(r);
                        for (int y = 32; y < 110; y++)
                            if (v.Air(x, y, z) && !v.Air(x, y - 1, z)) {
                                const int h = 1 + r.NextInt(5), reach = r.NextInt(3);
                                for (int dx = -reach; dx <= reach; dx++)
                                    for (int dz = -reach; dz <= reach; dz++)
                                        for (int k = 0; k < h - std::abs(dx) - std::abs(dz); k++)
                                            if (v.Air(x + dx, y + k, z + dz))
                                                v.Set(x + dx, y + k, z + dz, id.basalt);
                                break;
                            }
                    }
                }
            }
        // BDS 1.26.66.1 pack: rule-specific small vegetation follows the giant
        // fungus replay. Each scatter has its own coordinate and feature stream.
        // The counts, vertical extents and nested z/y/x triangular distribution
        // are from the vanilla rules. Substrate and pass ordering remain partial.
        struct PlantRule {
            const char* name;
            int biome, count, tries, minY;
            uint16_t block;
        };
        const PlantRule plantRules[] = {
            {"minecraft:crimson_feature", crimson, 24, 24, 33, id.crimsonFungus},
            {"minecraft:crimson_fungus_warped_feature", warped, 1, 24, 33, id.crimsonFungus},
            {"minecraft:crimson_roots_feature", crimson, 80, 64, 0, id.crimsonRoots},
            {"minecraft:crimson_roots_soul_sand_valley_feature", soulValley, 1, 64, 0, id.crimsonRoots},
            {"minecraft:crimson_roots_warped_feature", warped, 1, 64, 0, id.crimsonRoots},
            {"minecraft:nether_sprouts_feature_rules", warped, 128, 64, 0, id.sprouts},
            {"minecraft:warped_fungus_crimson_feature", crimson, 2, 24, 33, id.warpedFungus},
            {"minecraft:warped_fungus_feature", warped, 20, 24, 33, id.warpedFungus},
            {"minecraft:warped_roots_feature", warped, 32, 64, 0, id.warpedRoots}};
        const auto level = static_cast<uint32_t>(bedrock::LevelSeed32(seed));
        const auto multipliers = bedrock::LargeFeatureMultipliers(level);
        for (int oz = -1; oz <= 1; ++oz)
            for (int ox = -1; ox <= 1; ++ox) {
                const int cx = chunkX + ox, cz = chunkZ + oz;
                const uint32_t base = bedrock::DecorationSeed(level, multipliers, cx, cz);
                for (const auto& rule : plantRules) {
                    const auto salt = bedrock::FeatureRuleSeed(base, bedrock::FeatureRuleHash(rule.name));
                    bedrock::MersenneTwister scatter(salt), shape(salt);
                    auto triangle = [&](int radius) {
                        return shape.NextInt(radius + 1) + shape.NextInt(radius + 1) - radius;
                    };
                    for (int n = 0; n < rule.count; ++n) {
                        const int x = cx * 16 + scatter.NextInt(16), z = cz * 16 + scatter.NextInt(16),
                                  y = rule.minY + scatter.NextInt(120 - rule.minY);
                        if (v.BiomeAt(x, y, z) != rule.biome)
                            continue;
                        for (int k = 0; k < rule.tries; ++k) {
                            const int pz = z + triangle(8), py = y + triangle(4), px = x + triangle(8);
                            // Single-block selection consumes a word even when
                            // the sampled destination cannot accept the plant.
                            (void)shape.NextInt(1);
                            if (!v.Air(px, py, pz))
                                continue;
                            const auto below = v.Get(px, py - 1, pz);
                            if (below == id.warpedNylium || below == id.crimsonNylium ||
                                (rule.block != id.sprouts && below == id.soulSoil))
                                v.Set(px, py, pz, rule.block);
                        }
                    }
                }
            }
        NativeSoulSand(v, seed, soulValley);
    }
}
