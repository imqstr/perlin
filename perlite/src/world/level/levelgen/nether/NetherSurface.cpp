#include "world/level/levelgen/nether/NetherSurface.hpp"

#include "world/level/block/BlockCatalog.hpp"

#include <algorithm>

namespace perlin::server::nether {
    bedrock::MersenneTwister ChunkRandom(int chunkX, int chunkZ) {
        return bedrock::MersenneTwister(
            static_cast<uint32_t>(static_cast<uint64_t>(static_cast<int64_t>(chunkX)) * 341873128712ull +
                                  static_cast<uint64_t>(static_cast<int64_t>(chunkZ)) * 132897987541ull));
    }

    BedrockLayers DrawBedrock(bedrock::MersenneTwister& random) {
        BedrockLayers layers;
        for (auto& v : layers.floor) {
            v = static_cast<uint8_t>(2 + random.NextInt(4));
        }
        for (auto& v : layers.roof) {
            v = static_cast<uint8_t>(1 + random.NextInt(5));
        }
        return layers;
    }

    void ApplyForestSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                            uint16_t foundation, uint16_t lava, uint16_t top, uint8_t roofThickness) {
        for (int y = 0; y < 128; ++y) {
            const bool roof = y == 127 - static_cast<int>(roofThickness);
            const bool floor =
                y + 1 < 128 && (substrate[y + 1] == BlockRegistry::kAir || substrate[y + 1] == lava);
            out[y] = substrate[y] == foundation && (roof || floor) ? top : substrate[y];
        }
    }

    void ApplyCappedSurface(std::span<const uint16_t, 128> substrate, std::span<uint16_t, 128> out,
                            uint16_t foundation, uint16_t floor, uint16_t ceiling, int floorDepth,
                            int ceilingDepth, bool beach, uint16_t gravel, int seaLevel) {
        std::copy(substrate.begin(), substrate.end(), out.begin());
        for (int y = 1; y < 128; ++y) {
            if (substrate[y] == foundation && substrate[y - 1] != foundation) {
                for (int d = 0; d < ceilingDepth && y + d < 128 && substrate[y + d] == foundation; ++d) {
                    out[y + d] = ceiling;
                }
            } else if (substrate[y] != foundation && substrate[y - 1] == foundation) {
                for (int d = 1; d <= floorDepth && y - d >= 0 && substrate[y - d] == foundation; ++d) {
                    out[y - d] = beach && y - d >= seaLevel - 5 && y - d <= seaLevel ? gravel : floor;
                }
            }
        }
    }

    namespace {
        PositionalSeed WorldPositional(int64_t seed) {
            bedrock::LegacyRandom random(seed);
            return PositionalSeed(random);
        }
        bedrock::PerlinSimplex SkippedSimplex(int64_t seed, int octavesBefore, int levels) {
            constexpr int wordsPerOctave = 259;
            bedrock::MersenneTwister random(static_cast<uint32_t>(seed));
            random.Skip(octavesBefore * wordsPerOctave);
            return bedrock::PerlinSimplex(random, levels, false);
        }
        const std::vector<double> kPatchOctaves = {
            1.0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.013333333333333334};
    }

    Surface::Palette::Palette() {
        const auto block = [](const char* name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        };
        netherrack = block("netherrack");
        lava = block("lava");
        bedrock = block("bedrock");
        gravel = block("gravel");
        soulSand = block("soul_sand");
        soulSoil = block("soul_soil");
        basalt = block("basalt");
        blackstone = block("blackstone");
        crimsonNylium = block("crimson_nylium");
        warpedNylium = block("warped_nylium");
        wartBlock = block("nether_wart_block");
    }

    Surface::Surface(int64_t seed)
        : positional(WorldPositional(seed)),
          wastesDepth(positional.Named("minecraft:surface"), -6, 0.9381732587751008, {1.0, 1.0, 1.0}),
          soulSandLayer(positional.Named("minecraft:soul_sand_layer"), -8, 1.0569606747151457, kPatchOctaves),
          gravelLayer(positional.Named("minecraft:gravel_layer"), -8, 1.0569606747151457, kPatchOctaves),
          depth(SkippedSimplex(seed, 44, 4)), adjustment(SkippedSimplex(seed, 74, 3)) {
        for (uint32_t i = 0; i < 4; ++i) {
            bedrock::MersenneTwister random(static_cast<uint32_t>(seed) + i);
            materials.emplace_back(random);
        }
    }

    // Soul sand and gravel patches near the lava sea.
    void Surface::BuildWastes(int x, int z, std::span<uint16_t, 128> column) const {
        constexpr double patch = -0.012;
        const int surfaceDepth = static_cast<int>(static_cast<double>(wastesDepth.At(x, z)) * 2.75 + 3.0 +
                                                  positional.At(x, 0, z).NextDouble() * 0.25);
        const bool hole = surfaceDepth <= 0;
        const bool soulSand = static_cast<double>(soulSandLayer.At(x, z)) >= patch;
        const bool gravel = static_cast<double>(gravelLayer.At(x, z)) >= patch;
        int rockAbove = 0; // counts the block itself; lava does not end the run
        for (int y = 127; y >= 0; --y) {
            uint16_t& block = column[static_cast<size_t>(y)];
            if (block == BlockRegistry::kAir) {
                rockAbove = 0;
                continue;
            }
            if (block == palette.lava) {
                continue;
            }
            ++rockAbove;
            const bool nearSea = y + rockAbove < 35;
            if (rockAbove == 1 && y < 32 && hole) {
                block = palette.lava;
            } else if (rockAbove <= 1 + surfaceDepth && soulSand) {
                if (!hole && y + rockAbove >= 30 && nearSea) {
                    block = palette.soulSand;
                }
            } else if (rockAbove == 1 && y >= 31 && nearSea && gravel && (y >= 32 || !hole)) {
                block = palette.gravel;
            }
        }
    }

    uint16_t Surface::ForestTop(int x, int z, bool crimson) const {
        const float wx = static_cast<float>(x), wz = static_cast<float>(z);
        if (crimson) {
            const float wart = adjustment.Sum3d(wx, 0, wz) * (1.0f / 7.0f);
            if (wart >= -0.75f && wart < -0.5f) {
                return palette.wartBlock;
            }
        }
        const float bare = adjustment.Sum3d(wx * 0.1f, 0, wz * 0.1f) * (1.0f / 7.0f);
        return bare >= 0.4f && bare < 1.0f ? palette.netherrack
               : crimson                   ? palette.crimsonNylium
                                           : palette.warpedNylium;
    }

    void Surface::Build(int chunkX, int chunkZ, const BiomeGrid& biomes, std::span<uint16_t> blocks) const {
        auto random = ChunkRandom(chunkX, chunkZ);
        const BedrockLayers layers = DrawBedrock(random);
        const auto depthNoise = depth.Region(chunkX, chunkZ, 0.0625f);
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                const size_t index = static_cast<size_t>(x * 16 + z);
                const std::span<uint16_t, 128> column(blocks.data() + index * 128, 128);
                const int wx = chunkX * 16 + x, wz = chunkZ * 16 + z;
                const float baseDepth = depthNoise[static_cast<size_t>(z * 16 + x)] / 3.0f + 3.0f;
                const auto capDepth = [&] {
                    return std::max(0, static_cast<int>(baseDepth + random.NextFloat() * 0.25f));
                };
                const int floorDepth = capDepth();
                std::array<uint16_t, 128> substrate;
                std::ranges::copy(column, substrate.begin());
                switch (const Biome biome = biomes.At(x, z)) {
                case Biome::Wastes:
                    BuildWastes(wx, wz, column);
                    break;
                case Biome::CrimsonForest:
                case Biome::WarpedForest:
                    ApplyForestSurface(substrate, column, palette.netherrack, palette.lava,
                                       ForestTop(wx, wz, biome == Biome::CrimsonForest), layers.roof[index]);
                    break;
                case Biome::SoulSandValley:
                case Biome::BasaltDeltas: {
                    const int ceilingDepth = capDepth();
                    const bool deltas = biome == Biome::BasaltDeltas;
                    const float nx = static_cast<float>(wx) / 16.0f, nz = static_cast<float>(wz) / 16.0f,
                                ny = static_cast<float>(kSeaLevel);
                    const bool firstFloor =
                        materials[0].Sample(nx, ny, nz) >= materials[1].Sample(nx, ny, nz);
                    const bool firstCeiling =
                        materials[2].Sample(nx, ny, nz) >= materials[3].Sample(nx, ny, nz);
                    const bool beach = !deltas && materials[0].Sample(nx / 2, 109, nz / 2) > 0;
                    const uint16_t first = deltas ? palette.basalt : palette.soulSand,
                                   second = deltas ? palette.blackstone : palette.soulSoil;
                    ApplyCappedSurface(substrate, column, palette.netherrack, firstFloor ? first : second,
                                       deltas || firstCeiling ? first : second, floorDepth, ceilingDepth,
                                       beach, palette.gravel, kSeaLevel);
                    break;
                }
                }
                std::fill_n(column.begin(), layers.floor[index], palette.bedrock);
                std::fill_n(column.end() - layers.roof[index], layers.roof[index], palette.bedrock);
            }
        }
    }
}
