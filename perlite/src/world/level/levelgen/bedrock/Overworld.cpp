#include "world/level/levelgen/bedrock/Overworld.hpp"

#include "world/level/levelgen/GeneratorBiomes.hpp"
#include "world/level/levelgen/bedrock/Spawn.hpp"

#include <algorithm>

namespace perlin::server::bedrock {
    namespace {
        PositionalFactory WorldFactory(int64_t seed) {
            Xoroshiro random(seed);
            return random.ForkPositional();
        }

        void StoreBlocks(const ProtoChunk& chunk, ChunkColumn& out) {
            std::array<uint16_t, kCells> cells;
            for (int section = 0; section < kSections; ++section) {
                const uint16_t* blocks = chunk.blocks.data() + section * kCells;
                for (int y = 0; y < 16; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        for (int x = 0; x < 16; ++x) {
                            cells[static_cast<size_t>(CellIndex(x, y, z))] = *blocks++;
                        }
                    }
                }
                out.SetSection(section, cells.data());
            }
        }

        void StoreBiomes(const ProtoChunk& chunk, const BiomeVolume& biomes, ChunkColumn& out) {
            std::array<uint8_t, kCells> ids;
            for (int section = 0; section < kSections; ++section) {
                const int bottom = kMinY + section * 16;
                if (int id = 0; biomes.UniformAt(bottom, id)) {
                    out.FillBlockBiomes(section, static_cast<uint8_t>(id));
                    continue;
                }
                for (int x = 0; x < 16; ++x) {
                    for (int z = 0; z < 16; ++z) {
                        for (int y = 0; y < 16; ++y) {
                            ids[static_cast<size_t>(CellIndex(x, y, z))] =
                                static_cast<uint8_t>(biomes.IdAt(x, bottom + y, z));
                        }
                    }
                }
                out.SetBlockBiomes(section, ids.data());
            }
            for (int x = 0; x < 16; ++x) {
                for (int z = 0; z < 16; ++z) {
                    const int top = std::max<int>(chunk.tops[static_cast<size_t>((z << 4) | x)], kSeaLevel);
                    const auto id = static_cast<uint8_t>(biomes.IdAt(x, top, z));
                    out.SetBiome(x, z, GeneratorBiomeOf(id), id);
                }
            }
        }
    }

    OverworldBackend::OverworldBackend(const ServerConfig& config)
        : seed(static_cast<int64_t>(config.seed)), random(WorldFactory(seed)), terrain(random),
          cornerNoises(random), aquiferNoises(random), fill(random, GenBlocks::Get()), surface(seed, random),
          carvers(static_cast<uint32_t>(LevelSeed32(seed))), features(seed) {
        BiomeTree::Overworld();
        if (!config.generateStructures) {
            return;
        }
        structure::WorldProbe probe;
        probe.seed = seed;
        probe.ground = [this](int x, int z) {
            return GroundAt(x, z);
        };
        probe.surface = [this](int x, int z) {
            return std::max(GroundAt(x, z), kSeaLevel + 1);
        };
        probe.biome = [this](int x, int y, int z) {
            return GeneratorBiomeOf(static_cast<uint8_t>(BiomeAt(x, y, z)));
        };
        structures = std::make_unique<structure::StructureGenerator>(nullptr, std::move(probe));
    }

    std::shared_ptr<const SurfaceWindow::Tile> OverworldBackend::SurfaceTile(int cx, int cz) const {
        return surfaceTiles.Get(cx, cz, [&] {
            SurfaceWindow::Tile tile;
            for (int x = 0; x < 4; ++x) {
                for (int z = 0; z < 4; ++z) {
                    tile[static_cast<size_t>(x * 4 + z)] =
                        static_cast<int16_t>(terrain.PreliminarySurface(cx * 4 + x, cz * 4 + z));
                }
            }
            return tile;
        });
    }

    SurfaceWindow OverworldBackend::Surfaces(int cx, int cz) const {
        return SurfaceWindow(cx, cz, [&](int x, int z) {
            return SurfaceTile(x, z);
        });
    }

    int OverworldBackend::GroundAt(int x, int z) const {
        const auto tile = SurfaceTile(x >> 4, z >> 4);
        const int y = (*tile)[static_cast<size_t>(((x & 15) >> 2) * 4 + ((z & 15) >> 2))];
        return y == kSurfaceNotFound ? kSeaLevel : std::clamp(y + 1, kMinY + 1, kMinY + kHeight - 1);
    }

    std::shared_ptr<const CornerColumns> OverworldBackend::Corners(int cx, int cz) const {
        return corners.Get(cx, cz, [&] {
            return MakeCornerColumns(terrain, cornerNoises, cx, cz);
        });
    }

    std::shared_ptr<const OverworldBackend::BiomeSamples> OverworldBackend::SamplesAt(int x8, int z8) const {
        return biomeSamples.Get(x8, z8, [&] {
            const DimensionDefinition def = terrain.Definition();
            const BiomeTree& tree = BiomeTree::Overworld();
            const ClimateColumn column = terrain.Column(x8 * kSampleSpacing, z8 * kSampleSpacing);
            BiomeSamples samples(static_cast<size_t>(SampleLevels(def.height)));
            // Equal distances keep the biome below.
            BiomeTree::Nearest nearest{};
            for (size_t i = 0; i < samples.size(); ++i) {
                const int y = def.minY + (static_cast<int>(i) - 1) * kSampleSpacing;
                nearest = tree.Find(column.Point(y), i ? &nearest : nullptr);
                samples[i] = tree.BiomeId(nearest);
            }
            return samples;
        });
    }

    BiomeVolume OverworldBackend::Biomes(int cx, int cz) const {
        const DimensionDefinition def = terrain.Definition();
        const int levels = SampleLevels(def.height);
        std::vector<int> samples(static_cast<size_t>(kSampleColumns * kSampleColumns * levels));
        for (int x = 0; x < kSampleColumns; ++x) {
            for (int z = 0; z < kSampleColumns; ++z) {
                std::ranges::copy(*SamplesAt(cx * 2 - 1 + x, cz * 2 - 1 + z),
                                  samples.begin() + SampleIndex(x, z, 0, levels));
            }
        }
        return BiomeVolume::Resolve(samples, LevelSeed32(seed), cx, cz, def.minY, def.height);
    }

    int OverworldBackend::BiomeAt(int x, int y, int z) const {
        const DimensionDefinition def = terrain.Definition();
        return BiomeVolume::ResolvePoint(
            LevelSeed32(seed), x, std::clamp(y, def.minY, def.Top() - 1), z, [&](int sx, int sy, int sz) {
                const auto samples = SamplesAt(sx >> 3, sz >> 3);
                return (*samples)[static_cast<size_t>((sy - def.minY) / kSampleSpacing + 1)];
            });
    }

    OverworldBackend::Terrain OverworldBackend::Build(int cx, int cz) const {
        const DimensionDefinition def = terrain.Definition();
        Terrain out{ProtoChunk(cx, cz, def.minY, def.height), Biomes(cx, cz)};
        const SurfaceWindow heights = Surfaces(cx, cz);
        AquiferSampler aquifer(aquiferNoises, terrain, heights, cx, cz);
        const NoiseChunk noise(Corners(cx, cz), Corners(cx + 1, cz), Corners(cx, cz + 1),
                               Corners(cx + 1, cz + 1));
        fill.Run(terrain, noise, aquifer, out.blocks);
        surface.Build(terrain, out.blocks, out.biomes, heights);
        carvers.Carve(aquifer, out.blocks);
        return out;
    }

    void OverworldBackend::Generate(std::span<const ChunkPos> positions, std::span<ChunkColumn> out) {
        for (size_t i = 0; i < std::min(positions.size(), out.size()); ++i) {
            const Terrain built = Build(positions[i].x, positions[i].z);
            StoreBlocks(built.blocks, out[i]);
            StoreBiomes(built.blocks, built.biomes, out[i]);
        }
    }

    void OverworldBackend::Decorate(ChunkPos pos, const ChunkColumn* const region[], ChunkColumn& out) const {
        features.Decorate(pos, region, out);
        // Structures replace the features in their way.
        if (structures) {
            structures->Place(pos.x, pos.z, out);
        }
    }

    bool OverworldBackend::LocateStructure(const std::string& type, int fromX, int fromZ, int radius, int& x,
                                           int& z, bool& available) {
        available = structures != nullptr;
        return structures && structures->Locate(type, fromX, fromZ, radius, x, z);
    }

    bool OverworldBackend::LocateBiome(int biome, int fromX, int fromZ, int radius,
                                       const std::atomic<bool>& cancel, int& x, int& y, int& z) {
        if (biome < 0 || biome >= static_cast<int>(kGeneratorBiomes.size()) || radius < 0) {
            return false;
        }
        const int index = BiomeByName(kGeneratorBiomes[static_cast<size_t>(biome)].bedrockName);
        if (index < 0 || !kBiomeTable[index].generated) {
            return false;
        }
        const int id = kBiomeTable[index].id;
        const std::string_view name = kBiomeTable[index].name;
        const bool cave = name == "lush_caves" || name == "dripstone_caves" || name == "deep_dark";
        const auto check = [&](int px, int pz) {
            const auto matches = [&](int py) {
                if (BiomeAt(px, py, pz) != id) {
                    return false;
                }
                x = px;
                y = py;
                z = pz;
                return true;
            };
            if (!cave) {
                return matches(std::max(GroundAt(px, pz), kSeaLevel));
            }
            return std::ranges::any_of(std::array{-48, -32, -16, 0, 16, 32, 48}, matches);
        };
        constexpr int step = 32;
        for (int r = 0; r <= radius / step; ++r) {
            if (cancel.load()) {
                return false;
            }
            const int reach = r * step;
            for (int i = -reach; i <= reach; i += step) {
                if (check(fromX + i, fromZ - reach) || (r && check(fromX + i, fromZ + reach))) {
                    return true;
                }
            }
            for (int i = step - reach; i < reach; i += step) {
                if (check(fromX - reach, fromZ + i) || check(fromX + reach, fromZ + i)) {
                    return true;
                }
            }
        }
        return false;
    }

    bool OverworldBackend::FindSpawn(int& x, int& y, int& z) {
        const auto [sx, sz] = SpawnColumn(terrain);
        const ProtoChunk chunk = Build(sx >> 4, sz >> 4).blocks;
        int top = chunk.minY + chunk.height - 1;
        while (top > chunk.minY && chunk.Get(sx & 15, top, sz & 15) == BlockRegistry::kAir) {
            --top;
        }
        x = sx;
        y = top + 1;
        z = sz;
        return true;
    }
}
