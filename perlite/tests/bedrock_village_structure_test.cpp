#include "world/level/structure/Structures.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"
#include "world/level/levelgen/vanilla/BiomeData.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace perlin::server;
using namespace perlin::server::structure;

// Write a small, synthetic big-endian template, not a redistributed game asset.
static void WriteTemplate(const fs::path& path) {
    std::ofstream out(path, std::ios::binary);
    auto u8 = [&](unsigned v) {
        out.put(static_cast<char>(v & 255));
    };
    auto u32 = [&](unsigned v) {
        for (int s = 24; s >= 0; s -= 8)
            u8(v >> s);
    };
    auto text = [&](std::string_view s) {
        u8(static_cast<unsigned>(s.size() >> 8));
        u8(static_cast<unsigned>(s.size()));
        out.write(s.data(), s.size());
    };
    auto tag = [&](unsigned t, std::string_view name) {
        u8(t);
        text(name);
    };
    auto ints = [&](std::string_view name, unsigned x, unsigned y, unsigned z) {
        tag(9, name);
        u8(3);
        u32(3);
        u32(x);
        u32(y);
        u32(z);
    };
    tag(10, "");
    ints("size", 9, 7, 9);
    tag(9, "palette");
    u8(10);
    u32(2);
    tag(8, "Name");
    text("minecraft:cobblestone");
    u8(0);
    tag(8, "Name");
    text("minecraft:air");
    u8(0);
    tag(9, "blocks");
    u8(10);
    u32(2);
    ints("pos", 2, 2, 3);
    tag(3, "state");
    u32(0);
    u8(0);
    ints("pos", 3, 2, 4);
    tag(3, "state");
    u32(1);
    u8(0);
    u8(0);
}

int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    const fs::path data(argv[1]);
    std::string error;
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),
                                       (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 2;
    }
    const auto temp =
        fs::temp_directory_path() /
        ("perlite-village-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path path;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(path, ec);
        }
    } cleanup{temp};
    auto write = [&](std::string_view path) {
        const auto file = temp / (std::string(path) + ".nbt");
        fs::create_directories(file.parent_path());
        WriteTemplate(file);
    };
    const std::string towns = "village/plains/town_centers/";
    const std::array<std::string, 4> names{"plains_fountain_01", "plains_meeting_point_1",
                                           "plains_meeting_point_2", "plains_meeting_point_3"};
    for (const auto& name : names)
        write(towns + name);
    write("village/desert/town_centers/desert_meeting_point_1");
    write("village/desert/town_centers/desert_meeting_point_2");
    write("village/desert/town_centers/desert_meeting_point_3");
    write("village/plains/streets/corner_01");
    write("village/plains/streets/straight_03");
    write("village/plains/streets/crossroad_02");
    write("village/plains/houses/plains_tannery_1");
    write("village/plains/houses/plains_library_1");
    write("village/plains/houses/plains_large_farm_1");
    // Other village styles must follow the registered order and weights, not
    // their lexicographically sorted filenames. Deliberately provide a subset.
    write("village/savanna/streets/corner_01");
    write("village/savanna/streets/straight_04");
    write("village/savanna/streets/crossroad_02");
    write("village/snowy/streets/square_01");
    write("village/snowy/streets/straight_04");
    write("village/snowy/streets/crossroad_01"); // not registered in the native pool
    write("village/taiga/streets/straight_04");
    write("village/taiga/streets/crossroad_01");
    write("village/desert/streets/corner_01");
    write("village/desert/streets/straight_01");
    write("village/desert/streets/square_01");
    write("village/savanna/houses/savanna_large_farm_1");
    write("village/savanna/houses/savanna_small_farm");
    write("village/snowy/houses/snowy_medium_house_3");
    write("village/snowy/houses/snowy_farm_1");
    write("village/taiga/houses/taiga_large_farm_1");
    write("village/taiga/houses/taiga_small_farm_1");
    write("village/desert/houses/desert_large_farm_1");
    write("village/desert/houses/desert_farm_2");
    write("village/plains/terminators/terminator_01");
    auto store = std::make_shared<TemplateStore>(temp.string());
    auto checkPool = [&](std::string_view pool,
                         std::initializer_list<std::pair<std::string_view, int>> expected) {
        std::vector<std::string> wanted;
        for (const auto& [name, count] : expected)
            for (int i = 0; i < count; ++i)
                wanted.push_back(std::string(pool) + "/" + std::string(name));
        return store->Pool(pool) == wanted;
    };
    if (!checkPool("village/savanna/streets", {{"corner_01", 2}, {"straight_04", 7}, {"crossroad_02", 1}}) ||
        !checkPool("village/snowy/streets", {{"square_01", 2}, {"straight_04", 7}}) ||
        !checkPool("village/taiga/streets", {{"straight_04", 7}, {"crossroad_01", 1}}) ||
        !checkPool("village/desert/streets", {{"corner_01", 3}, {"straight_01", 4}, {"square_01", 3}}) ||
        !checkPool("village/savanna/houses", {{"savanna_large_farm_1", 10}, {"savanna_small_farm", 8}}) ||
        !checkPool("village/snowy/houses", {{"snowy_medium_house_3", 1}, {"snowy_farm_1", 4}}) ||
        !checkPool("village/taiga/houses", {{"taiga_large_farm_1", 8}, {"taiga_small_farm_1", 1}}) ||
        !checkPool("village/desert/houses", {{"desert_large_farm_1", 8}, {"desert_farm_2", 4}}))
        return 11;
    if (store->Fallback("village/plains/houses") != "village/plains/terminators" ||
        store->Fallback("village/plains/streets") != "village/plains/terminators")
        return 12;
    const auto& desert = store->Pool("minecraft:village/desert/town_centers");
    if (desert.size() != 7 || !desert[0].ends_with("point_1") || !desert[2].ends_with("point_1") ||
        !desert[3].ends_with("point_2") || !desert[5].ends_with("point_2") || !desert[6].ends_with("point_3"))
        return 3;
    const auto& streets = store->Pool("village/plains/streets");
    if (streets.size() != 10 || !streets[1].ends_with("corner_01") || !streets[2].ends_with("straight_03") ||
        !streets[8].ends_with("straight_03") || !streets[9].ends_with("crossroad_02"))
        return 4;
    const auto& houses = store->Pool("village/plains/houses");
    if (houses.size() != 20 || !houses[3].ends_with("tannery_1") || !houses[4].ends_with("library_1") ||
        !houses[9].ends_with("library_1") || !houses[10].ends_with("large_farm_1"))
        return 5;
    int plains = -1;
    for (int i = 0; i < vanilla::kBiomeCount; ++i)
        if (std::string_view(vanilla::kBiomes[i].java) == "plains")
            plains = i;
    if (plains < 0)
        return 6;
    WorldProbe probe;
    probe.seed = 1;
    probe.surface = probe.ground = [](int, int) {
        return 60;
    };
    probe.generatedGround = [](int, int) {
        return 80;
    };
    // Only the start-chunk center is accepted as a plains village biome.
    probe.biome = [plains](int x, int y, int z) {
        return x == 152 && y == 80 && z == 808 ? plains : -1;
    };
    // Verify the deterministic assembly stream, separately from native layout parity.
    bedrock::MersenneTwister rng(bedrock::RegionSeed(1, 0, 1, 10387312));
    rng.Skip(4);
    const int rotation = rng.NextInt(4);
    (void)rng.NextFloat();
    const auto selected = towns + names[static_cast<size_t>(rng.NextInt(4))];
    StructureGenerator gen(store, probe), repeat(store, probe);
    auto findVillage = [](const auto& starts) -> std::shared_ptr<const Start> {
        for (const auto& start : starts)
            if (start->type == "village_plains" && start->chunkX == 9 && start->chunkZ == 50)
                return start;
        return nullptr;
    };
    const auto start = findVillage(gen.StartsNear(9, 50));
    if (!start || start->pieces.size() != 1)
        return 7;
    const auto& first = start->pieces.front();
    if (first.x != 144 || first.y != 79 || first.z != 800 || first.turns != rotation ||
        first.tmpl->name != selected)
        return 8;
    (void)repeat.StartsNear(8, 49);
    const auto again = findVillage(repeat.StartsNear(9, 50));
    if (!again || again->pieces.size() != 1)
        return 9;
    const auto& second = again->pieces.front();
    if (first.tmpl->name != second.tmpl->name || first.turns != second.turns || first.x != second.x ||
        first.y != second.y || first.z != second.z)
        return 10;
    std::cout
        << "Village pool order and weights for all five styles, house/street fallbacks, start-chunk biome, RNG draw order, generated height and repeatability passed\n";
}
