#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/GeneratorBiomes.hpp"
#include "world/level/structure/Structures.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <map>

using namespace perlin::server;
using namespace perlin::server::structure;

namespace {
    WorldProbe FlatWorld(const char* biome) {
        WorldProbe probe;
        probe.seed = 12345;
        probe.surface = probe.ground = [](int, int) {
            return 70;
        };
        probe.biome = [index = GeneratorBiomeIndex(biome)](int, int, int) {
            return index;
        };
        return probe;
    }

    ChunkColumn FlatChunk() {
        const uint16_t dirt = BlockCatalog::Instance().DefaultBlock("dirt");
        ChunkColumn column;
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                for (int y = -64; y < 70; ++y) {
                    column.Set(x, y, z, dirt);
                }
            }
        }
        return column;
    }

    bool SameBlocks(const ChunkColumn& a, const ChunkColumn& b) {
        for (int x = 0; x < 16; ++x) {
            for (int z = 0; z < 16; ++z) {
                for (int y = -64; y < 320; ++y) {
                    if (a.Get(x, y, z) != b.Get(x, y, z)) {
                        return false;
                    }
                }
            }
        }
        return true;
    }

    int Fail(const char* what) {
        std::fprintf(stderr, "%s\n", what);
        return 1;
    }
}

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    const std::filesystem::path blocks = std::filesystem::path(argv[1]) / "blocks";
    std::string error;
    if (!BlockCatalog::Instance().Load((blocks / "block_states.json").string(),
                                       (blocks / "block_destroy.tsv").string(), error)) {
        return Fail(error.c_str());
    }

    Blueprint chest("chest", 1, 1, 1);
    chest.Chest(0, 0, 0, "north", "chests/simple_dungeon");
    const auto facing = [](const char* direction) {
        return BlockCatalog::Instance().Resolve(
            "chest[minecraft:cardinal_direction=" + std::string(direction) + "]");
    };
    if (chest.Blocks(1, false).front() != facing("east") ||
        chest.Blocks(0, true).front() != facing("south") || chest.Blocks(1, true).front() != facing("west")) {
        return Fail("a turned blueprint must turn its blocks");
    }

    const StructureGenerator plains(FlatWorld("plains")), again(FlatWorld("plains"));
    int x = 0, z = 0;
    if (!plains.Locate("village", 0, 0, 100, x, z)) {
        return Fail("no village on a flat plain");
    }
    const int cx = x >> 4, cz = z >> 4;
    std::shared_ptr<const Start> village;
    for (const auto& start : plains.StartsNear(cx, cz)) {
        if (start->type == "village_plains") {
            village = start;
        }
    }
    if (!village || village->pieces.size() < 5) {
        return Fail("a village has a well and at least four houses");
    }
    std::map<std::pair<int, int>, ChunkColumn> placed;
    size_t villagers = 0, expected = 0;
    for (const Piece& piece : village->pieces) {
        expected += piece.blueprint->Mobs().size();
    }
    for (int dx = -4; dx <= 4; ++dx) {
        for (int dz = -4; dz <= 4; ++dz) {
            ChunkColumn column = FlatChunk();
            plains.Place(cx + dx, cz + dz, column);
            villagers += static_cast<size_t>(
                std::ranges::count(column.generated, "minecraft:villager_v2", &GeneratedExtra::text));
            placed.emplace(std::pair(dx, dz), std::move(column));
        }
    }
    if (villagers != expected) {
        return Fail("each villager must appear in exactly one chunk");
    }
    for (int dx = 4; dx >= -4; --dx) {
        for (int dz = 4; dz >= -4; --dz) {
            ChunkColumn column = FlatChunk();
            again.Place(cx + dx, cz + dz, column);
            if (!SameBlocks(column, placed.at({dx, dz}))) {
                return Fail("the order chunks are made in must not change them");
            }
        }
    }

    const StructureGenerator desert(FlatWorld("desert"));
    if (!desert.Locate("desert_pyramid", 0, 0, 100, x, z) || desert.Locate("swamp_hut", 0, 0, 100, x, z)) {
        return Fail("the biome decides which temple is built");
    }
    std::printf("Turned blueprints, whole villages in any chunk order and temples by biome passed\n");
    return 0;
}
