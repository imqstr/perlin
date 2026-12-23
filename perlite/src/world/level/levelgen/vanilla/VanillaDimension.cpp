#include "world/level/levelgen/vanilla/VanillaDimension.hpp"
#include "world/level/end/EndGen.hpp"
#include "world/level/levelgen/vanilla/NetherGen.hpp"
#include "world/level/levelgen/bedrock/Surface.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/level/levelgen/vanilla/BiomeZoom.hpp"
#include "world/level/levelgen/vanilla/VanillaSurface.hpp"

#include <algorithm>
#include <cmath>
#include <thread>
#include <unordered_map>

namespace perlin::server::vanilla {

    namespace {
        constexpr int kLevelHeight = 256;
        constexpr int kLevelQuarts = kLevelHeight / 4;
        constexpr int kStorageQuartOffset = -(kMinY >> 2);

        int BiomeIndexOf(const char* java) {
            for (int i = 0; i < kBiomeCount; i++)
                if (std::string(java) == kBiomes[i].java)
                    return i;
            return 0;
        }

        int32_t Quantize(float v) {
            const float scaled = v * 10000.0f;
            return scaled != scaled ? 0 : static_cast<int32_t>(std::clamp(scaled, -2.0e9f, 2.0e9f));
        }

        int SectionOf(int block) {
            return block >> 4;
        }
    }

    std::unique_ptr<VanillaDimensionBackend>
    VanillaDimensionBackend::Create(const ServerConfig& config, int dimension, std::string& error) {
        std::unique_ptr<VanillaDimensionBackend> b(new VanillaDimensionBackend());
        b->instance = NextBackendInstance();
        b->dimension = dimension;
        b->pack = DataPack::Embedded();
        const std::string name = dimension == kNether ? "nether" : "end";
        json::Value settings;
        if (!json::Parse(b->pack->Read("worldgen/noise_settings/" + name + ".json"), settings)) {
            error = "the built-in data has no noise_settings/" + name + ".json";
            return nullptr;
        }
        const int64_t seed = static_cast<int64_t>(config.seed);
        b->graph = std::make_unique<DensityGraph>(*b->pack, seed, settings["legacy_random_source"].Bool());
        const json::Value& router = settings["noise_router"];
        if (dimension == kNether) {
            auto node = std::make_shared<DfNode>();
            node->op = DfNode::Op::NetherDensity;
            node->netherDensity = std::make_shared<LegacyNetherDensity>(seed);
            b->netherClimate = std::make_shared<LegacyNetherClimate>(seed);
            for (uint32_t i = 0; i < 4; ++i) {
                bedrock::MersenneTwister r(static_cast<uint32_t>(seed) + i);
                b->netherCappedMaterials.emplace_back(r);
            }
            // Native Nether octave initialization order: density stacks precede
            // the four surface-depth octaves.
            bedrock::MersenneTwister depthRandom(static_cast<uint32_t>(seed));
            depthRandom.Skip(44 * 259);
            b->netherSurfaceDepth = std::make_shared<bedrock::PerlinSimplex>(depthRandom, 4, false);
            // The Nether adjustment field starts four octave initializations
            // before the Overworld material-adjustment field.
            bedrock::MersenneTwister surfaceRandom(static_cast<uint32_t>(seed));
            surfaceRandom.Skip(74 * 259);
            b->netherSurfaceAdjustment = std::make_shared<bedrock::PerlinSimplex>(surfaceRandom, 3, false);
            b->finalDensity = std::move(node);
        } else {
            auto node = std::make_shared<DfNode>();
            node->op = DfNode::Op::EndDensity;
            node->endDensity = std::make_shared<LegacyEndDensity>(seed);
            b->finalDensity = std::move(node);
        }
        b->temperature = b->graph->Inline(router["temperature"]);
        b->vegetation = b->graph->Inline(router["vegetation"]);
        if (dimension == kEnd) {
            auto islands = std::make_shared<DfNode>();
            islands->op = DfNode::Op::LegacyEndIslands;
            islands->endDensity = b->finalDensity->endDensity;
            islands->yDependent = false;
            b->erosion = std::move(islands);
        } else
            b->erosion = b->graph->Inline(router["erosion"]);
        json::Value zero;
        zero.kind = json::Value::Kind::Number;
        zero.number = 0.0;
        b->zero = b->graph->Inline(zero);
        if (!b->finalDensity) {
            error = "noise_settings/" + name + ".json has no final_density";
            return nullptr;
        }
        b->seaLevel = static_cast<int>(settings["sea_level"].Int(dimension == kNether ? 32 : 0));
        b->genMinY = static_cast<int>(settings["noise"]["min_y"].Int(0));
        b->genHeight = static_cast<int>(settings["noise"]["height"].Int(128));
        const BlockCatalog& catalog = BlockCatalog::Instance();
        const std::string block =
            settings["default_block"]["Name"].String(settings["default_block"].String());
        const std::string fluid =
            settings["default_fluid"]["Name"].String(settings["default_fluid"].String());
        b->defaultBlock = catalog.DefaultBlock(block.starts_with("minecraft:") ? block.substr(10) : block);
        b->lava = catalog.DefaultBlock("lava");
        b->aquifers.disabled = true;
        b->aquifers.ok = true;
        b->aquifers.seaLevel = b->seaLevel;
        b->aquifers.defaultFluid =
            static_cast<uint8_t>(fluid.ends_with("lava")    ? VanillaAquifer::Substance::Lava
                                 : fluid.ends_with("water") ? VanillaAquifer::Substance::Water
                                                            : VanillaAquifer::Substance::Air);
        VanillaMaterials::Options options;
        options.rules = name;
        options.seaLevel = b->seaLevel;
        options.minY = b->genMinY;
        options.height = b->genHeight;
        options.defaultBlock = block;
        options.externalBedrockLayers = dimension == kNether;
        options.preliminary = b->graph->Inline(router["chunk_surface_level"]);
        b->materials = VanillaMaterials::Load(*b->pack, *b->graph, options);
        // The Java cave carver is incompatible with the legacy Bedrock Nether density.
        // Native additional cave carving remains to be implemented.
        b->zoomSeed = ObfuscateBiomeSeed(seed);
        b->netherPoints = {{0, 0, 0, BiomeIndexOf("nether_wastes")},
                           {4000, 0, 0, BiomeIndexOf("crimson_forest")},
                           {0, -5000, 0, BiomeIndexOf("soul_sand_valley")},
                           {-5000, 0, 1750, BiomeIndexOf("basalt_deltas")},
                           {0, 5000, 3750, BiomeIndexOf("warped_forest")}};
        b->worldSeed = seed;
        b->endCenter = BiomeIndexOf("the_end");
        b->endHighlands = BiomeIndexOf("end_highlands");
        b->endMidlands = BiomeIndexOf("end_midlands");
        b->endIslands = BiomeIndexOf("small_end_islands");
        b->endBarrens = BiomeIndexOf("end_barrens");
        if (config.generateStructures) {
            auto store = structure::TemplateStore::Find(
                config.structurePack.empty() ? config.resolvedVanillaPack : config.structurePack,
                config.dataDir);
            structure::WorldProbe probe;
            probe.seed = static_cast<int64_t>(config.seed);
            probe.dimension = dimension;
            probe.minY = 0;
            probe.maxY = dimension == kNether ? 127 : 255;
            const VanillaDimensionBackend* me = b.get();
            probe.surface = [me, dimension](int x, int z) {
                if (dimension == kNether)
                    return 64;
                return me->SurfaceY(x, z);
            };
            const VanillaDimensionBackend* self = b.get();
            probe.biome = [self](int x, int y, int z) {
                return self->BiomeAt(x, y, z);
            };
            b->structures = std::make_shared<structure::StructureGenerator>(store, probe);
        }
        return b;
    }

    void VanillaDimensionBackend::Decorate(ChunkPos pos, const ChunkColumn* const region[],
                                           ChunkColumn& out) const {
        if (dimension == kEnd) {
            theend::Decorate(worldSeed, pos.x, pos.z, region, out, *finalDensity->endDensity);
        } else if (dimension == kNether) {
            if (structures)
                structures->Place(pos.x, pos.z, out);
        }
        if (dimension == kEnd && structures)
            structures->Place(pos.x, pos.z, out);
        if (dimension == kNether) {
            DecorateNether(worldSeed, pos.x, pos.z, region, out);
        }
    }

    int VanillaDimensionBackend::SearchNether(const int32_t target[2], int& hint) const {
        const auto distance = [&](const NetherPoint& p) {
            const int64_t dt = static_cast<int64_t>(target[0]) - p.temperature;
            const int64_t dh = static_cast<int64_t>(target[1]) - p.humidity;
            return dt * dt + dh * dh + static_cast<int64_t>(p.offset) * p.offset;
        };
        int best = hint;
        int64_t bestDistance = hint >= 0 ? distance(netherPoints[static_cast<size_t>(hint)]) : INT64_MAX;
        for (size_t i = 0; i < netherPoints.size(); i++) {
            const int64_t d = distance(netherPoints[i]);
            if (bestDistance > d) {
                bestDistance = d;
                best = static_cast<int>(i);
            }
        }
        hint = best;
        return netherPoints[static_cast<size_t>(best)].biome;
    }

    int VanillaDimensionBackend::EndBiome(int quartX, int quartY, int quartZ) const {
        const int blockX = quartX * 4, blockY = quartY * 4, blockZ = quartZ * 4;
        const int64_t sx = SectionOf(blockX), sz = SectionOf(blockZ);
        if (sx * sx + sz * sz <= 4096)
            return endCenter;
        const int wx = (SectionOf(blockX) * 2 + 1) * 8, wz = (SectionOf(blockZ) * 2 + 1) * 8;
        const double h = static_cast<double>(erosion->Eval(wx, blockY, wz));
        if (h > 0.25)
            return endHighlands;
        if (h >= -0.0625)
            return endMidlands;
        if (h < -0.21875)
            return endIslands;
        return endBarrens;
    }

    const uint8_t* VanillaDimensionBackend::ChunkFill(int chunkX, int chunkZ, const int32_t* primed) const {
        constexpr int layers = ChunkColumn::kQuartLayers;
        using Fill = std::array<uint8_t, static_cast<size_t>(16 * layers)>;
        thread_local std::unordered_map<uint64_t, std::unique_ptr<Fill>> cache;
        thread_local uint64_t owner = 0;
        if (owner != instance) {
            cache.clear();
            owner = instance;
        }
        const uint64_t key =
            (static_cast<uint64_t>(static_cast<uint32_t>(chunkX)) << 32) | static_cast<uint32_t>(chunkZ);
        if (const auto it = cache.find(key); it != cache.end())
            return it->second->data();
        if (cache.size() >= 2048)
            cache.clear();
        auto fill = std::make_unique<Fill>();
        // The End island climate is independent of altitude and constant in
        // each noise chunk; do not resample the simplex neighbourhood 1024 times.
        if (dimension == kEnd) {
            fill->fill(static_cast<uint8_t>(EndBiome(chunkX * 4, 0, chunkZ * 4)));
            const uint8_t* out = fill->data();
            cache.emplace(key, std::move(fill));
            return out;
        }
        // The sampled BDS Nether climate is invariant with altitude. Evaluate
        // each horizontal quart once and repeat it through all storage layers.
        (void)primed;
        int hint = -1;
        for (int qx = 0; qx < 4; ++qx)
            for (int qz = 0; qz < 4; ++qz) {
                const auto climate = netherClimate->At(chunkX * 16 + qx * 4, chunkZ * 16 + qz * 4);
                const int32_t target[2] = {Quantize(climate[0]), Quantize(climate[1])};
                const auto biome = static_cast<uint8_t>(SearchNether(target, hint));
                for (int qy = 0; qy < layers; ++qy)
                    (*fill)[ChunkColumn::QuartIndex(qx, qy, qz)] = biome;
            }
        const uint8_t* out = fill->data();
        cache.emplace(key, std::move(fill));
        return out;
    }

    int VanillaDimensionBackend::NoiseBiome(int quartX, int quartY, int quartZ) const {
        const int qy = std::clamp(quartY, 0, kLevelQuarts - 1) + kStorageQuartOffset;
        return ChunkFill(quartX >> 2, quartZ >> 2)[ChunkColumn::QuartIndex(quartX & 3, qy, quartZ & 3)];
    }

    int VanillaDimensionBackend::BiomeAt(int x, int y, int z) const {
        if (dimension == kNether)
            return NoiseBiome(x >> 2, 0, z >> 2);
        const QuartPos3 q = ZoomedQuart(zoomSeed, x, y, z);
        return NoiseBiome(q.x, q.y, q.z);
    }

    void VanillaDimensionBackend::Generate(std::span<const ChunkPos> positions, std::span<ChunkColumn> out) {
        std::vector<float> density(static_cast<size_t>(256 * genHeight));
        for (size_t n = 0; n < positions.size() && n < out.size(); n++) {
            DfCacheScope cache(true);
            const int cx = positions[n].x, cz = positions[n].z;
            DfChunkGrid grid(cx * 16, cz * 16, genMinY, genHeight);
            if (dimension == kNether) {
                finalDensity->netherDensity->Fill(cx, cz, density);
            } else {
                finalDensity->endDensity->Fill(cx, cz, density);
            }
            Build(cx, cz, density.data(), out[n]);
        }
    }

    void VanillaDimensionBackend::PrimeChunkFill(int chunkX, int chunkZ, const int32_t* targets) const {
        if (dimension != kNether)
            return;
        ChunkFill(chunkX, chunkZ, targets);
    }

    void VanillaDimensionBackend::Build(int cx, int cz, const float* density, ChunkColumn& column) const {
        thread_local std::vector<uint16_t> blocks;
        blocks.assign(static_cast<size_t>(16 * 16 * kHeight), 0);
        const std::function<int(int, int, int)> biomeAt = [this](int x, int y, int z) {
            return BiomeAt(x, y, z);
        };
        {
            VanillaAquifer aquifer(aquifers, cx, cz, genMinY, genHeight);
            for (int x = 0; x < 16; x++)
                for (int z = 0; z < 16; z++) {
                    uint16_t* col = blocks.data() + static_cast<size_t>((x * 16 + z) * kHeight);
                    for (int y = genMinY; y < genMinY + genHeight; y++) {
                        const float d =
                            density[static_cast<size_t>((x * 16 + z) * genHeight + (y - genMinY))];
                        const VanillaAquifer::Substance s =
                            aquifer.Compute(cx * 16 + x, y, cz * 16 + z, static_cast<double>(d));
                        col[y - kMinY] = s == VanillaAquifer::Substance::Solid  ? defaultBlock
                                         : s == VanillaAquifer::Substance::Lava ? lava
                                                                                : static_cast<uint16_t>(0);
                    }
                }
            std::array<uint8_t, 256> biomes{};
            for (int x = 0; x < 16; x++)
                for (int z = 0; z < 16; z++)
                    biomes[static_cast<size_t>(x * 16 + z)] =
                        static_cast<uint8_t>(BiomeAt(cx * 16 + x, genMinY + genHeight / 2, cz * 16 + z));
            // The capped BDS biome builder replaces a thin exposed stone cap,
            // not an entire stone run. Retain the original density substrate
            // for the native Nether surface writers.
            std::vector<uint16_t> substrate;
            if (dimension == kNether)
                substrate = blocks;
            if (materials)
                materials->Apply(cx, cz, biomes.data(), blocks.data(), nullptr, biomeAt);
            if (dimension == kNether) {
                static const int soul = BiomeIndexOf("soul_sand_valley"),
                                 deltas = BiomeIndexOf("basalt_deltas");
                const auto& catalog = BlockCatalog::Instance();
                const uint16_t soulSand = catalog.DefaultBlock("soul_sand"),
                               soulSoil = catalog.DefaultBlock("soul_soil"),
                               basalt = catalog.DefaultBlock("basalt"),
                               blackstone = catalog.DefaultBlock("blackstone"),
                               gravel = catalog.DefaultBlock("gravel");
                static const int crimson = BiomeIndexOf("crimson_forest"),
                                 warped = BiomeIndexOf("warped_forest");
                const uint16_t crimsonNylium = catalog.DefaultBlock("crimson_nylium"),
                               warpedNylium = catalog.DefaultBlock("warped_nylium"),
                               wart = catalog.DefaultBlock("nether_wart_block");
                const auto bedrockLayers = NetherBedrock(cx, cz);
                const auto capNoise = netherSurfaceDepth->Region(cx, cz, 0.0625f);
                auto capRandom = NetherChunkRandom(cx, cz);
                capRandom.Skip(512);
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z) {
                        const int b = biomes[x * 16 + z];
                        const size_t offset = static_cast<size_t>(x * 16 + z) * kHeight - kMinY;
                        const float baseDepth = capNoise[z * 16 + x] / 3.0f + 3.0f;
                        const int floorDepth =
                            std::max(0, static_cast<int>(baseDepth + capRandom.NextFloat() * 0.25f));
                        const int ceilingDepth =
                            (b == soul || b == deltas)
                                ? std::max(0, static_cast<int>(baseDepth + capRandom.NextFloat() * 0.25f))
                                : 0;
                        if (b == crimson || b == warped) {
                            // Both forest biomes use a one-block nylium cap and
                            // netherrack foundation. The crimson biome has a second
                            // ordered adjustment (default frequency scale 1).
                            const float wx = static_cast<float>(cx * 16 + x),
                                        wz = static_cast<float>(cz * 16 + z);
                            const float n =
                                netherSurfaceAdjustment->Sum3d(wx * 0.1f, 0, wz * 0.1f) * (1.0f / 7.0f);
                            uint16_t top = n >= 0.4f && n < 1.0f
                                               ? defaultBlock
                                               : (b == crimson ? crimsonNylium : warpedNylium);
                            if (b == crimson) {
                                const float wartNoise =
                                    netherSurfaceAdjustment->Sum3d(wx, 0, wz) * (1.0f / 7.0f);
                                if (wartNoise >= -0.75f && wartNoise < -0.5f)
                                    top = wart;
                            }
                            ApplyNetherForestSurface(
                                std::span<const uint16_t, 128>(substrate.data() + offset, 128),
                                std::span<uint16_t, 128>(blocks.data() + offset, 128), defaultBlock, lava,
                                top, bedrockLayers.roof[x * 16 + z]);
                            continue;
                        }
                        if (b != soul && b != deltas)
                            continue;
                        const float wx = (cx * 16 + x) / 16.0f, wz = (cz * 16 + z) / 16.0f;
                        const bool firstFloor =
                            netherCappedMaterials[0].Sample(wx, static_cast<float>(seaLevel), wz) >=
                            netherCappedMaterials[1].Sample(wx, static_cast<float>(seaLevel), wz);
                        const bool firstCeiling =
                            netherCappedMaterials[2].Sample(wx, static_cast<float>(seaLevel), wz) >=
                            netherCappedMaterials[3].Sample(wx, static_cast<float>(seaLevel), wz);
                        const bool beach = netherCappedMaterials[0].Sample(wx / 2, 109, wz / 2) > 0;
                        const uint16_t floor = b == deltas ? (firstFloor ? basalt : blackstone)
                                                           : (firstFloor ? soulSand : soulSoil);
                        const uint16_t ceiling = b == deltas ? basalt : (firstCeiling ? soulSand : soulSoil);
                        ApplyNetherCappedSurface(
                            std::span<const uint16_t, 128>(substrate.data() + offset, 128),
                            std::span<uint16_t, 128>(blocks.data() + offset, 128), defaultBlock, floor,
                            ceiling, floorDepth, ceilingDepth, b == soul && beach, gravel, seaLevel);
                    }
            }
            if (dimension == kNether) {
                const uint16_t bedrockId = BlockCatalog::Instance().DefaultBlock("bedrock");
                const auto layers = NetherBedrock(cx, cz);
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z) {
                        const size_t i = static_cast<size_t>(x * 16 + z);
                        uint16_t* col = blocks.data() + i * kHeight;
                        for (int y = 0; y < layers.floor[i]; ++y)
                            col[y - kMinY] = bedrockId;
                        for (int y = 128 - layers.roof[i]; y < 128; ++y)
                            col[y - kMinY] = bedrockId;
                    }
            }
            std::array<uint16_t, kCells> cells;
            for (int sec = 0; sec < kSections; sec++) {
                for (int x = 0; x < 16; x++)
                    for (int z = 0; z < 16; z++)
                        for (int y = 0; y < 16; y++)
                            cells[static_cast<size_t>(CellIndex(x, y, z))] =
                                blocks[static_cast<size_t>((x * 16 + z) * kHeight + sec * 16 + y)];
                column.SetSection(sec, cells.data());
            }
            for (int x = 0; x < 16; x++)
                for (int z = 0; z < 16; z++) {
                    const uint8_t b = biomes[static_cast<size_t>(x * 16 + z)];
                    column.SetBiome(x, z, b, NetworkBiome(b));
                }
            const uint8_t* fill = ChunkFill(cx, cz);
            std::vector<uint8_t> network(static_cast<size_t>(16 * ChunkColumn::kQuartLayers));
            for (size_t i = 0; i < network.size(); i++)
                network[i] = NetworkBiome(fill[i]);
            column.SetQuartBiomes(fill, network.data());
            std::array<uint8_t, kCells> blockBiomes{};
            for (int sec = 0; sec < kSections; ++sec) {
                const int y0 = kMinY + sec * 16;
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        for (int y = 0; y < 16; ++y)
                            blockBiomes[CellIndex(x, y, z)] =
                                NetworkBiome(BiomeAt(cx * 16 + x, y0 + y, cz * 16 + z));
                column.SetBlockBiomes(sec, blockBiomes.data());
            }
        }
    }

    bool VanillaDimensionBackend::LocateBiome(int biome, int fromX, int fromZ, int radius,
                                              const std::atomic<bool>& cancel, int& x, int& y, int& z) {
        constexpr int kStep = 16;
        const int height = dimension == kNether ? 64 : 60;
        for (int r = 0; r <= radius / kStep; r++) {
            if (cancel.load())
                return false;
            for (int dx = -r; dx <= r; dx++)
                for (int dz = -r; dz <= r; dz++) {
                    if (std::max(std::abs(dx), std::abs(dz)) != r)
                        continue;
                    const int px = fromX + dx * kStep, pz = fromZ + dz * kStep;
                    if (BiomeAt(px, height, pz) == biome) {
                        x = px;
                        y = height;
                        z = pz;
                        return true;
                    }
                }
        }
        return false;
    }
}
