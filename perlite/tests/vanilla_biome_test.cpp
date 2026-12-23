#include "server/Config.hpp"
#include "test_util.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/vanilla/VanillaSurface.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

using namespace perlin::server;
using namespace perlin::server::vanilla;

static int IndexOf(const std::string& javaName) {
    for (int i = 0; i < kBiomeCount; i++)
        if (javaName == kBiomes[i].java)
            return i;
    return -1;
}

static void TestLookup(const char* path) {
    std::ifstream in(path);
    CHECK(in.good());
    std::string line;
    int checked = 0, wrong = 0;
    while (std::getline(in, line)) {
        std::istringstream ls(line);
        int32_t t[6];
        std::string name;
        if (!(ls >> t[0] >> t[1] >> t[2] >> t[3] >> t[4] >> t[5] >> name))
            continue;
        const int want = IndexOf(name.substr(name.find(':') + 1));
        const int got = FindBiome(t);
        CHECK(got == FindBiomeLinear(t));
        checked++;
        if (want != got) {
            if (wrong++ < 5)
                std::printf("target (%d %d %d %d %d %d): java %s, ours %s\n", t[0], t[1], t[2], t[3], t[4],
                            t[5], name.c_str(), kBiomes[got].java);
        }
    }
    std::printf("biome lookup: %d samples, %d differ from Java's lookup\n", checked, wrong);
    CHECK(checked >= 29000);
    CHECK(wrong == 0);
}

static void TestSearchAgreesWithLinear() {
    uint64_t state = 0x9E3779B97F4A7C15ull;
    const auto next = [&] {
        state ^= state << 13;
        state ^= state >> 7;
        state ^= state << 17;
        return state;
    };
    int differ = 0;
    for (int i = 0; i < 20000; i++) {
        int32_t t[6];
        for (int d = 0; d < 6; d++)
            t[d] = static_cast<int32_t>(next() % 24001) - 12000;
        if (i % 3 == 0)
            t[4] = 0;
        if (FindBiome(t) != FindBiomeLinear(t))
            differ++;
    }
    std::printf("indexed biome search: %d of 20000 random targets differ from the linear scan\n", differ);
    CHECK(differ == 0);
}

static void TestTable() {
    CHECK(kBiomePointCount == 7594);
    CHECK(kBiomeCount >= 50);
    std::set<std::string> seen;
    for (int i = 0; i < kBiomeCount; i++) {
        const BiomeMaterials& b = kBiomes[i];
        CHECK(seen.insert(b.java).second);
        CHECK(b.top[0] != 0 && b.mid[0] != 0 && b.foundation[0] != 0 && b.seaFloor[0] != 0 && b.sea[0] != 0);
        CHECK(b.seaFloorDepth >= 0 && b.seaFloorDepth <= 16);
    }

    CHECK(std::string(kBiomes[IndexOf("desert")].top) == "minecraft:sand");
    CHECK(std::string(kBiomes[IndexOf("badlands")].top) == "minecraft:red_sand" &&
          std::string(kBiomes[IndexOf("badlands")].mid) == "minecraft:hardened_clay");
    CHECK(std::string(kBiomes[IndexOf("plains")].top) == "minecraft:grass_block");
    CHECK(std::string(kBiomes[IndexOf("mangrove_swamp")].top) == "minecraft:mud");
    CHECK(std::string(kBiomes[IndexOf("warm_ocean")].seaFloor) == "minecraft:sand" &&
          kBiomes[IndexOf("warm_ocean")].seaFloorDepth == 3);
}

static void TestLayers() {
    VanillaSurface s;
    const BlockCatalog& c = BlockCatalog::Instance();
    const SurfaceMaterial& plains = s.Materials()[static_cast<size_t>(IndexOf("plains"))];
    const SurfaceMaterial& warm = s.Materials()[static_cast<size_t>(IndexOf("warm_ocean"))];

    const int top = 80 - kMinY;
    CHECK(s.BlockAt(plains, top, top, true) == c.DefaultBlock("grass_block"));
    for (int d = 1; d <= kMidLayers; d++)
        CHECK(s.BlockAt(plains, top - d, top, true) == c.DefaultBlock("dirt"));
    CHECK(s.BlockAt(plains, top - kMidLayers - 1, top, true) == s.Stone());
    CHECK(s.BlockAt(plains, -10 - kMinY, top, true) == s.Deepslate());
    CHECK(s.BlockAt(plains, 0, top, true) == s.Bedrock());

    CHECK(s.BlockAt(plains, 100 - kMinY, top, false) == 0);
    CHECK(s.BlockAt(plains, kSeaLevel - kMinY, top, false) == plains.sea);
    CHECK(s.BlockAt(plains, kSeaLevel + 1 - kMinY, top, false) == 0);

    const int shallow = (kSeaLevel - 2) - kMinY;
    CHECK(s.BlockAt(plains, shallow, shallow, true) == s.Dirt());
    const int deep = (kSeaLevel - 20) - kMinY;
    CHECK(s.BlockAt(plains, deep, deep, true) == plains.seaFloor);

    const int fourDown = (kSeaLevel - 4) - kMinY;
    CHECK(s.BlockAt(warm, fourDown, fourDown, true) == warm.seaFloor);
    CHECK(warm.seaFloor == c.DefaultBlock("sand"));
    CHECK(VanillaSurface::TopOf(std::vector<float>(kHeight, -1.0f).data()) == -1);
}

int main(int argc, char** argv) {
    BlockCatalog::Instance().LoadBuiltin();
    TestTable();
    TestSearchAgreesWithLinear();
    TestLayers();
    if (argc > 1)
        TestLookup(argv[1]);
    if (g_failed) {
        std::printf("vanilla_biome_test: %d failed\n", g_failed);
        return 1;
    }
    std::printf("vanilla_biome_test ok\n");
    return 0;
}
