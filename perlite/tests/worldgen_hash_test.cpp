// Every finished chunk listed in fixtures/worldgen_hashes.txt must stay the same, block for block.
#include "server/Config.hpp"
#include "util/ThreadPool.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/ChunkManager.hpp"
#include "world/level/levelgen/bedrock/Biomes.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/level/levelgen/vanilla/VanillaDimension.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <future>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace perlin::server;

namespace {
    struct Hasher {
        uint64_t value = 14695981039346656037ull;
        void Add(uint32_t v) {
            for (int i = 0; i < 4; ++i, v >>= 8) {
                value = (value ^ (v & 0xFF)) * 1099511628211ull;
            }
        }
        void Add(std::string_view text) {
            for (const char c : text) {
                Add(static_cast<uint8_t>(c));
            }
        }
        std::string Text() const {
            char out[17];
            std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(value));
            return out;
        }
    };

    std::string BlocksOf(const ChunkColumn& column) {
        Hasher h;
        const auto& registry = BlockRegistry::Instance();
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                for (int y = kMinY; y < kMinY + kHeight; ++y) {
                    h.Add(static_cast<uint32_t>(registry.Hash(column.Get(x, y, z))));
                    if (const uint16_t liquid = column.GetLiquid(x, y, z)) {
                        h.Add(static_cast<uint32_t>(registry.Hash(liquid)));
                    }
                }
            }
        }
        return h.Text();
    }

    std::string BiomesAndExtrasOf(const ChunkColumn& column) {
        Hasher h;
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                h.Add(column.NetBiome(x, z));
                for (int y = kMinY; y < kMinY + kHeight; ++y) {
                    h.Add(column.BlockNetBiome(x, y, z));
                }
            }
        }
        for (const auto& extra : column.generated) {
            h.Add(extra.kind);
            h.Add(static_cast<uint32_t>(extra.x));
            h.Add(static_cast<uint32_t>(extra.y));
            h.Add(static_cast<uint32_t>(extra.z));
            h.Add(extra.text);
        }
        return h.Text();
    }

    std::unique_ptr<TerrainBackend> Backend(uint64_t seed, int dimension) {
        ServerConfig config;
        config.seed = seed;
        std::string error;
        return dimension == kOverworld ? CreateTerrainBackend(config).backend
                                       : vanilla::VanillaDimensionBackend::Create(config, dimension, error);
    }

    class World {
    public:
        World(uint64_t worldSeed, int worldDimension, std::vector<std::string>& output)
            : seed(worldSeed), dimension(worldDimension), out(output), workers(perlin::HardwareThreads()),
              chunks(Backend(worldSeed, worldDimension), workers, 0, worldDimension) {}

        void Line(const std::string& text) {
            out.push_back(std::to_string(seed) + " " + std::to_string(dimension) + " " + text);
        }
        void Add(ChunkPos p) {
            if (std::ranges::find(wanted, p) == wanted.end()) {
                wanted.push_back(p);
            }
        }
        void Around(int x, int z, int reach) {
            for (int dz = -reach; dz <= reach; ++dz) {
                for (int dx = -reach; dx <= reach; ++dx) {
                    Add({(x >> 4) + dx, (z >> 4) + dz});
                }
            }
        }
        void Structure(const std::string& type, int reach, int radius = 160) {
            int x = 0, z = 0;
            bool available = false;
            if (!chunks.Backend().LocateStructure(type, 0, 0, radius, x, z, available)) {
                Line("structure " + type + " none");
                return;
            }
            Line("structure " + type + " " + std::to_string(x) + " " + std::to_string(z));
            Around(x, z, reach);
        }
        void Biomes(const std::vector<const char*>& names, int radius = 1600) {
            struct Found {
                bool ok = false;
                int x = 0, y = 0, z = 0;
            };
            std::vector<std::future<Found>> searches;
            const std::atomic<bool> cancel{false};
            for (const char* name : names) {
                searches.push_back(std::async(std::launch::async, [&, name] {
                    Found f;
                    for (int i = 0; i < vanilla::kBiomeCount; ++i) {
                        if (std::string_view(vanilla::kBiomes[i].java) == name) {
                            f.ok = chunks.Backend().LocateBiome(i, 0, 0, radius, cancel, f.x, f.y, f.z);
                        }
                    }
                    return f;
                }));
            }
            for (size_t i = 0; i < names.size(); ++i) {
                const Found f = searches[i].get();
                Line(std::string("biome ") + names[i] +
                     (f.ok ? " " + std::to_string(f.x) + " " + std::to_string(f.y) + " " + std::to_string(f.z)
                           : " none"));
                if (f.ok) {
                    Around(f.x, f.z, 0);
                }
            }
        }
        void Finish() {
            const auto begin = std::chrono::steady_clock::now();
            for (size_t loaded = 0; loaded < wanted.size();) {
                loaded = 0;
                for (const ChunkPos& p : wanted) {
                    loaded += chunks.Get(p) != nullptr;
                }
                chunks.Pump();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            const double seconds =
                std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
            std::printf("seed %llu dimension %d: %zu chunks in %.2f s\n",
                        static_cast<unsigned long long>(seed), dimension, wanted.size(), seconds);
            for (const ChunkPos& p : wanted) {
                const ChunkColumn& column = chunks.Get(p)->column;
                Line("chunk " + std::to_string(p.x) + " " + std::to_string(p.z) + " " + BlocksOf(column) +
                     " " + BiomesAndExtrasOf(column));
            }
        }

        uint64_t seed;
        int dimension;
        std::vector<std::string>& out;
        perlin::ThreadPool workers;
        ChunkManager chunks;
        std::vector<ChunkPos> wanted;
    };

    std::vector<std::string> Compute() {
        std::vector<std::string> out;
        for (const uint64_t seed : {uint64_t{12345}, uint64_t{42}, uint64_t{18446744072635812000ull}}) {
            {
                World world(seed, kOverworld, out);
                int x = 0, y = 0, z = 0;
                if (world.chunks.Backend().FindSpawn(x, y, z)) {
                    world.Line("spawn " + std::to_string(x) + " " + std::to_string(y) + " " +
                               std::to_string(z));
                    world.Around(x, z, 2);
                }
                for (int i = -2; i <= 2; ++i) {
                    for (int j = -2; j <= 2; ++j) {
                        world.Add({i * 61 + j, j * 67 - i});
                    }
                }
                world.Add({120000, -90000});
                for (const char* type :
                     {"village_plains", "village_desert", "village_savanna", "village_snowy", "village_taiga",
                      "pillager_outpost", "ancient_city", "trail_ruins", "desert_pyramid", "jungle_pyramid",
                      "swamp_hut", "igloo", "shipwreck", "ocean_ruin", "ruined_portal", "buried_treasure",
                      "monument", "stronghold"}) {
                    world.Structure(type, 1);
                }
                world.Structure("mineshaft", 2);
                world.Structure("mansion", 1, 400);
                if (seed == 12345) {
                    world.Biomes({"plains",
                                  "sunflower_plains",
                                  "desert",
                                  "savanna",
                                  "badlands",
                                  "eroded_badlands",
                                  "wooded_badlands",
                                  "jungle",
                                  "sparse_jungle",
                                  "bamboo_jungle",
                                  "forest",
                                  "flower_forest",
                                  "birch_forest",
                                  "dark_forest",
                                  "pale_garden",
                                  "taiga",
                                  "snowy_taiga",
                                  "old_growth_pine_taiga",
                                  "old_growth_spruce_taiga",
                                  "swamp",
                                  "mangrove_swamp",
                                  "mushroom_fields",
                                  "meadow",
                                  "cherry_grove",
                                  "grove",
                                  "snowy_slopes",
                                  "frozen_peaks",
                                  "jagged_peaks",
                                  "stony_peaks",
                                  "stony_shore",
                                  "windswept_hills",
                                  "windswept_gravelly_hills",
                                  "windswept_savanna",
                                  "ice_spikes",
                                  "snowy_plains",
                                  "beach",
                                  "snowy_beach",
                                  "river",
                                  "frozen_river",
                                  "ocean",
                                  "warm_ocean",
                                  "lukewarm_ocean",
                                  "cold_ocean",
                                  "frozen_ocean",
                                  "deep_frozen_ocean",
                                  "lush_caves",
                                  "dripstone_caves",
                                  "deep_dark"});
                }
                if (seed == 42) {
                    world.Biomes({"desert", "badlands", "eroded_badlands", "wooded_badlands", "flower_forest",
                                  "swamp", "mushroom_fields", "windswept_hills", "windswept_savanna",
                                  "warm_ocean", "lukewarm_ocean"},
                                 4800);
                }
                world.Finish();
            }
            {
                World world(seed, kNether, out);
                world.Around(0, 0, 3);
                for (int i = -2; i <= 2; ++i) {
                    for (int j = -2; j <= 2; ++j) {
                        world.Add({i * 23 + j, j * 29 - i});
                    }
                }
                for (const char* type : {"fortress", "bastion_remnant"}) {
                    world.Structure(type, 3);
                }
                for (const char* type : {"ruined_portal_nether", "nether_fossil"}) {
                    world.Structure(type, 1);
                }
                world.Biomes({"nether_wastes", "crimson_forest", "warped_forest", "soul_sand_valley",
                              "basalt_deltas"});
                world.Finish();
            }
            {
                World world(seed, kEnd, out);
                world.Around(0, 0, 4);
                for (int i = -3; i <= 3; ++i) {
                    for (int j = -3; j <= 3; ++j) {
                        world.Add({i * 41 + j, j * 37 - i});
                    }
                }
                world.Structure("end_city", 1);
                world.Biomes({"end_highlands", "end_midlands", "small_end_islands", "end_barrens"});
                world.Finish();
            }
        }
        return out;
    }
}

int main(int argc, char** argv) {
    if (argc != 3) {
        return 1;
    }
    const std::string data = argv[1];
    std::string error;
    if (!BlockCatalog::Instance().Load(data + "/blocks/block_states.json", data + "/blocks/block_destroy.tsv",
                                       error)) {
        std::printf("block data: %s\n", error.c_str());
        return 1;
    }
    const std::vector<std::string> got = Compute();
    std::vector<std::string> want;
    std::ifstream in(argv[2]);
    for (std::string line; std::getline(in, line);) {
        want.push_back(line);
    }
    if (got == want) {
        std::printf("%zu lines match\n", got.size());
        return 0;
    }
    for (const std::string& line : got) {
        const bool known = std::ranges::find(want, line) != want.end();
        std::printf("%s %s\n", known ? "=" : "+", line.c_str());
    }
    return 1;
}
