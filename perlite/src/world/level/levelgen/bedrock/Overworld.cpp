#include "world/level/levelgen/bedrock/Overworld.hpp"

#include "common/Log.hpp"
#include "world/level/levelgen/bedrock/Spawn.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace perlin::server::bedrock {
    namespace {
        uint8_t TableIndexOf(int biomeId);
    }

    std::string PackFolder(const ServerConfig& config) {
        if (config.vanillaPackResolved)
            return config.resolvedVanillaPack;
        return {};
    }

    struct OverworldBackend::Caches {
        struct Shard {
            std::mutex mutex;
            std::unordered_map<uint64_t, int16_t> surface;
            std::unordered_map<uint64_t, std::shared_ptr<const std::array<int16_t, 256>>> ground;
            std::unordered_map<uint64_t, std::shared_ptr<const CornerColumns>> corners;
            std::unordered_map<uint64_t, std::shared_ptr<const std::vector<int>>> biomes;
        };
        std::array<Shard, 16> shards;
        static uint64_t Key(int a, int b) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(a)) << 32) | static_cast<uint32_t>(b);
        }
        Shard& For(uint64_t key) {
            return shards[(key * 0x9E3779B97F4A7C15ull) >> 60];
        }
    };

    OverworldBackend::~OverworldBackend() = default;

    std::unique_ptr<OverworldBackend> OverworldBackend::Create(const ServerConfig& config,
                                                               std::string& error) {
        const std::string folder = PackFolder(config);
        // Explicit reference fixtures can still exercise the pack parser; normal worlds use native rules.
        auto pack = folder.empty() ? Pack::Builtin() : Pack::Load(folder, error);
        if (!pack)
            return nullptr;
        std::unique_ptr<OverworldBackend> b(new OverworldBackend());
        b->seed = static_cast<int64_t>(config.seed);
        b->pack = pack;
        b->spawnRules = std::make_unique<SpawnRules>(*pack);
        Xoroshiro random(b->seed);
        const PositionalFactory factory = random.ForkPositional();
        OverworldSettings settings = OverworldSettings::For(Preset::Default);
        b->terrain = std::make_unique<BedrockTerrain>(factory, settings, DimensionDefinition{});
        b->buffers = std::make_unique<BufferNoises>(factory);
        b->fill = std::make_unique<TerrainFill>(factory, GenBlocks::Get());
        b->surface = std::make_unique<SurfacePass>(b->seed, factory, *pack);
        b->carvers = std::make_unique<Carvers>(static_cast<uint32_t>(LevelSeed32(b->seed)));
        b->caches = std::make_unique<Caches>();
        (void)BiomeTree::Overworld();
        b->features = std::make_unique<FeatureDecorator>(b->seed, *pack);
        LogInfo("Bedrock feature rules: " + std::to_string(b->FeatureRuleCount()) + " supported, " +
                std::to_string(b->UnsupportedFeatureRuleCount()) + " unsupported");
        if (config.generateStructures) {
            auto store = structure::TemplateStore::Find(
                config.structurePack.empty() ? folder : config.structurePack, config.dataDir);
            structure::WorldProbe probe;
            probe.seed = b->seed;
            auto* self = b.get();
            probe.ground = [self](int x, int z) {
                return self->GroundAt(x, z);
            };
            probe.generatedGround = [self](int x, int z) {
                return self->GeneratedGroundAt(x, z);
            };
            probe.surface = [self](int x, int z) {
                return std::max(self->GroundAt(x, z), kSeaLevel + 1);
            };
            probe.biome = [self](int x, int y, int z) {
                return TableIndexOf(self->BiomeAt(x, y, z));
            };
            b->structures =
                std::make_unique<structure::StructureGenerator>(std::move(store), std::move(probe));
        }
        return b;
    }

    int OverworldBackend::PreliminarySurface(int qx, int qz) const {
        const uint64_t key = Caches::Key(qx, qz);
        auto& shard = caches->For(key);
        {
            std::lock_guard lock(shard.mutex);
            if (const auto it = shard.surface.find(key); it != shard.surface.end())
                return it->second;
        }
        const int v = terrain->PreliminarySurface(qx, qz);
        std::lock_guard lock(shard.mutex);
        if (shard.surface.size() > 1 << 16)
            shard.surface.clear();
        shard.surface.emplace(key, static_cast<int16_t>(v));
        return v;
    }

    int OverworldBackend::GroundAt(int x, int z) const {
        const int y = PreliminarySurface(x >> 2, z >> 2);
        return y == kSurfaceNotFound ? kSeaLevel : std::clamp(y + 1, kMinY + 1, kMinY + kHeight - 1);
    }

    int OverworldBackend::GeneratedGroundAt(int x, int z) const {
        const int cx = x >> 4, cz = z >> 4;
        const uint64_t key = Caches::Key(cx, cz);
        auto& shard = caches->For(key);
        const size_t index = static_cast<size_t>((z & 15) * 16 + (x & 15));
        {
            std::lock_guard lock(shard.mutex);
            if (const auto it = shard.ground.find(key); it != shard.ground.end())
                return (*it->second)[index];
        }
        const ProtoChunk chunk = Build(cx, cz);
        const auto& blocks = GenBlocks::Get();
        auto heights = std::make_shared<std::array<int16_t, 256>>();
        for (int lz = 0; lz < 16; ++lz)
            for (int lx = 0; lx < 16; ++lx) {
                int y = chunk.minY + chunk.height - 1;
                while (y >= chunk.minY) {
                    const auto id = chunk.Get(lx, y, lz);
                    if (id != blocks.air && id != blocks.water && id != blocks.lava)
                        break;
                    --y;
                }
                (*heights)[lz * 16 + lx] = static_cast<int16_t>(y + 1);
            }
        std::lock_guard lock(shard.mutex);
        if (shard.ground.size() >= 256)
            shard.ground.clear();
        return (*shard.ground.emplace(key, std::move(heights)).first->second)[index];
    }

    std::shared_ptr<const CornerColumns> OverworldBackend::Corners(int cx, int cz) const {
        const uint64_t key = Caches::Key(cx, cz);
        auto& shard = caches->For(key);
        {
            std::lock_guard lock(shard.mutex);
            if (const auto it = shard.corners.find(key); it != shard.corners.end())
                return it->second;
        }
        auto made = std::make_shared<const CornerColumns>(MakeCornerColumns(*terrain, *buffers, cx, cz));
        std::lock_guard lock(shard.mutex);
        if (shard.corners.size() > 256)
            shard.corners.clear();
        return shard.corners.emplace(key, std::move(made)).first->second;
    }

    std::shared_ptr<const std::vector<int>> OverworldBackend::BiomeColumn(int x, int z) const {
        const auto key = Caches::Key(x, z);
        auto& shard = caches->For(key);
        {
            std::lock_guard lock(shard.mutex);
            if (const auto it = shard.biomes.find(key); it != shard.biomes.end())
                return it->second;
        }
        const auto def = terrain->Definition();
        const int levels = SampleLevels(def.height), originY = def.minY - kSampleSpacing;
        const auto& tree = BiomeTree::Overworld();
        const auto column = terrain->Column(x, z);
        auto made = std::make_shared<std::vector<int>>(static_cast<size_t>(levels));
        BiomeTree::Nearest previous{};
        for (int i = 0; i < levels; ++i) {
            previous = tree.Find(column.Point(originY + i * kSampleSpacing), i ? &previous : nullptr);
            (*made)[static_cast<size_t>(i)] = tree.BiomeId(previous);
        }
        std::lock_guard lock(shard.mutex);
        if (shard.biomes.size() >= 1024)
            shard.biomes.clear();
        return shard.biomes.emplace(key, std::move(made)).first->second;
    }

    std::vector<int> OverworldBackend::BiomeSamples(int cx, int cz) const {
        const int levels = SampleLevels(terrain->Definition().height);
        std::vector<int> samples(static_cast<size_t>(kSampleColumns * kSampleColumns * levels));
        for (int xi = 0; xi < kSampleColumns; ++xi)
            for (int zi = 0; zi < kSampleColumns; ++zi) {
                auto column = BiomeColumn(cx * 16 - 8 + xi * 8, cz * 16 - 8 + zi * 8);
                std::copy(column->begin(), column->end(), samples.begin() + SampleIndex(xi, zi, 0, levels));
            }
        return samples;
    }

    int OverworldBackend::BiomeAt(int x, int y, int z) const {
        const auto def = terrain->Definition();
        return BiomeVolume::ResolvePoint(
            LevelSeed32(seed), x, std::clamp(y, def.minY, def.Top() - 1), z, [&](int sx, int sy, int sz) {
                auto column = BiomeColumn(sx, sz);
                return (*column)[static_cast<size_t>((sy - def.minY + kSampleSpacing) / kSampleSpacing)];
            });
    }

    ProtoChunk OverworldBackend::Build(int cx, int cz, BiomeVolume* biomesOut) const {
        const DimensionDefinition def = terrain->Definition();
        ProtoChunk chunk(cx, cz, def.minY, def.height);
        const auto own = Corners(cx, cz), east = Corners(cx + 1, cz), south = Corners(cx, cz + 1),
                   se = Corners(cx + 1, cz + 1);
        const NoiseChunk noise = NoiseChunk::Assemble(*own, *east, *south, *se);
        const SurfaceAt surfaceAt = [this](int qx, int qz) {
            return PreliminarySurface(qx, qz);
        };
        fill->Run(*terrain, noise, chunk, surfaceAt);
        BiomeVolume volume =
            BiomeVolume::Resolve(BiomeSamples(cx, cz), LevelSeed32(seed), cx, cz, def.minY, def.height);
        surface->Build(*terrain, chunk, volume);
        carvers->Carve(fill->Aquifer(), *terrain, surfaceAt, chunk);
        if (biomesOut)
            *biomesOut = std::move(volume);
        return chunk;
    }

    namespace {
        uint8_t TableIndexOf(int biomeId) {
            static const std::vector<int> map = [] {
                std::vector<int> m(256, 0);
                for (int i = 0; i < kBiomeTableSize; i++) {
                    if (kBiomeTable[i].id < 0 || kBiomeTable[i].id > 255)
                        continue;
                    for (int j = 0; j < vanilla::kBiomeCount; j++)
                        if (std::strcmp(vanilla::kBiomes[j].bedrock, kBiomeTable[i].pack) == 0) {
                            m[static_cast<size_t>(kBiomeTable[i].id)] = j;
                            break;
                        }
                }
                return m;
            }();
            return static_cast<uint8_t>(map[static_cast<size_t>(biomeId & 255)]);
        }
    }

    void OverworldBackend::Generate(std::span<const ChunkPos> positions, std::span<ChunkColumn> out) {
        for (size_t i = 0; i < std::min(positions.size(), out.size()); i++) {
            BiomeVolume volume;
            const ProtoChunk chunk = Build(positions[i].x, positions[i].z, &volume);
            ChunkColumn& col = out[i];
            std::array<uint16_t, kCells> cells{};
            for (int s = 0; s < chunk.height / 16; s++) {
                bool uniform = true;
                const uint16_t first = chunk.blocks[static_cast<size_t>(s * 16) * 256];
                for (int ly = 0; ly < 16; ly++)
                    for (int lz = 0; lz < 16; lz++)
                        for (int lx = 0; lx < 16; lx++) {
                            const uint16_t b = chunk.blocks[static_cast<size_t>(s * 16 + ly) * 256 +
                                                            static_cast<size_t>((lz << 4) | lx)];
                            cells[static_cast<size_t>(CellIndex(lx, ly, lz))] = b;
                            uniform &= b == first;
                        }
                const int section = s + ((chunk.minY - kMinY) >> 4);
                if (uniform)
                    col.FillSection(section, first);
                else
                    col.SetSection(section, cells.data());
            }
            std::array<uint8_t, kCells> biomeIds{};
            for (int s = 0; s < chunk.height / 16; ++s) {
                const int y0 = chunk.minY + s * 16;
                const int section = (y0 - kMinY) / 16;
                int uniformId = 0;
                if (volume.UniformAt(y0, uniformId)) {
                    col.FillBlockBiomes(section, static_cast<uint8_t>(uniformId));
                    continue;
                }
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        for (int y = 0; y < 16; ++y)
                            biomeIds[CellIndex(x, y, z)] = static_cast<uint8_t>(volume.IdAt(x, y0 + y, z));
                col.SetBlockBiomes(section, biomeIds.data());
            }
            for (int x = 0; x < 16; x++)
                for (int z = 0; z < 16; z++) {
                    const int top = std::max<int>(chunk.tops[static_cast<size_t>((z << 4) | x)], kSeaLevel);
                    const int id = volume.IdAt(x, top, z);
                    col.SetBiome(x, z, TableIndexOf(id), static_cast<uint8_t>(id));
                }
            col.generatedNow = true;
        }
    }

    void OverworldBackend::Decorate(ChunkPos pos, const ChunkColumn* const region[], ChunkColumn& out) const {
        if (features)
            features->Decorate(pos, region, out);
        // Template blocks take precedence over features replayed from raw terrain.
        if (structures)
            structures->Place(pos.x, pos.z, out);
    }

    bool OverworldBackend::LocateStructure(const std::string& type, int fromX, int fromZ, int radius, int& x,
                                           int& z, bool& available) {
        available = structures != nullptr;
        return structures && structures->Locate(type, fromX, fromZ, radius, x, z);
    }

    bool OverworldBackend::LocateBiome(int biome, int fromX, int fromZ, int radius,
                                       const std::atomic<bool>& cancel, int& x, int& y, int& z) {
        if (biome < 0 || biome >= vanilla::kBiomeCount || radius < 0)
            return false;
        const int index = BiomeByName(vanilla::kBiomes[biome].bedrock);
        if (index < 0 || !kBiomeTable[index].generated)
            return false;
        const int id = kBiomeTable[index].id;
        const std::string_view name = kBiomeTable[index].name;
        const bool cave = name == "lush_caves" || name == "dripstone_caves" || name == "deep_dark";
        constexpr int step = 32;
        for (int r = 0; r <= radius / step; ++r) {
            auto check = [&](int dx, int dz) {
                const int px = fromX + dx * step, pz = fromZ + dz * step;
                if (cancel.load(std::memory_order_relaxed))
                    return false;
                if (cave) {
                    for (int py : {-48, -32, -16, 0, 16, 32, 48})
                        if (BiomeAt(px, py, pz) == id) {
                            x = px;
                            y = py;
                            z = pz;
                            return true;
                        }
                } else {
                    const int py = std::max(GroundAt(px, pz), kSeaLevel);
                    if (BiomeAt(px, py, pz) == id) {
                        x = px;
                        y = py;
                        z = pz;
                        return true;
                    }
                }
                return false;
            };
            if (cancel.load(std::memory_order_relaxed))
                return false;
            for (int i = -r; i <= r; ++i)
                if (check(i, -r) || (r && check(i, r)))
                    return true;
            for (int i = 1 - r; i < r; ++i)
                if (check(-r, i) || check(r, i))
                    return true;
        }
        return false;
    }

    bool OverworldBackend::FindSpawn(int& x, int& y, int& z) {
        const auto [sx, sz] = SpawnColumn(*terrain);
        const ProtoChunk chunk = Build(sx >> 4, sz >> 4);
        const int lx = sx & 15, lz = sz & 15;
        int top = chunk.minY;
        for (int yy = chunk.minY + chunk.height - 1; yy >= chunk.minY; yy--)
            if (chunk.Get(lx, yy, lz) != 0) {
                top = yy;
                break;
            }
        x = sx;
        z = sz;
        y = std::max(top, chunk.minY) + 1;
        return true;
    }
}
