#include "world/level/levelgen/bedrock/Features.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Waterlog.hpp"
#include "util/Nbt.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <chrono>
#include <array>
#include <algorithm>
#include <tuple>
#include <cmath>

using namespace perlin::server;
namespace nbt = perlin::nbt;
using namespace perlin::server::bedrock;
namespace fs = std::filesystem;
void WriteFile(const fs::path& p, const std::string& data) {
    std::ofstream(p) << data;
}
nbt::Value List(nbt::Tag tag, std::vector<nbt::Value> items) {
    auto v = nbt::Value::Make(nbt::List);
    v.listType = tag;
    v.list = std::move(items);
    return v;
}
nbt::Value Int(int n) {
    auto v = nbt::Value::Make(nbt::Int);
    v.integer = n;
    return v;
}
nbt::Value Block(std::string_view name) {
    auto v = nbt::Value::Make(nbt::Compound);
    v.SetString("name", name);
    v.Set("states", nbt::Value::Make(nbt::Compound));
    v.SetInt("version", 18168865);
    return v;
}
int main(int argc, char** argv) {
    if (argc != 2)
        return 1;
    // The exposure test must use one random word for each eligible cell at
    // fractional probabilities, and no words at the two endpoints.
    {
        MersenneTwister actual(12345), expected(12345);
        if (OreRequiresExposureCheck(actual, 0.0) || !OreRequiresExposureCheck(actual, 1.0))
            return 21;
        for (int i = 0; i < 128; ++i) {
            const double chance = i % 2 ? 0.25 : 0.5;
            if (OreRequiresExposureCheck(actual, chance) != (expected.NextFloat() < chance))
                return 22;
        }
        if (actual.NextU32() != expected.NextU32())
            return 23;
    }
    // Independent BDS 1.26.66.1 query.noise observations, including
    // positive, negative and non-integer coordinates.
    for (const auto& [x, z, expected] :
         std::array<std::tuple<int, int, float>, 8>{{{-4, -4, .496898681f},
                                                     {-3, -4, .629466176f},
                                                     {-2, -4, .429424584f},
                                                     {-1, -4, -.215677917f},
                                                     {0, -4, -.598400354f},
                                                     {1, -4, -.00000026023568f},
                                                     {-4, -3, .0600728802f},
                                                     {0, -3, -.884074569f}}})
        if (std::abs(FeatureMolangNoise(x * .2f, z * .2f) - expected) > 1.e-6f) {
            std::cerr << "Molang noise mismatch\n";
            return 20;
        }
    std::string error;
    const fs::path data(argv[1]);
    if (!BlockCatalog::Instance().Load((data / "blocks/block_states.json").string(),
                                       (data / "blocks/block_destroy.tsv").string(), error)) {
        std::cerr << error << '\n';
        return 1;
    }
    const auto temp =
        fs::temp_directory_path() /
        ("perlite-feature-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    struct Cleanup {
        fs::path p;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(p, ec);
        }
    } cleanup{temp};
    for (auto d : {"biomes", "features", "feature_rules", "structures/test"})
        fs::create_directories(temp / d);
    WriteFile(temp / "biomes/plains.biome.json",
              R"({"minecraft:biome":{"components":{"minecraft:tags":{"tags":["test_biome"]}}}})");
    auto feature = [&](std::string id, std::string kind, std::string body) {
        WriteFile(temp / ("features/" + id + ".json"),
                  "{\"minecraft:" + kind + "\":{\"description\":{\"identifier\":\"test:" + id + "\"}," +
                      body + "}}");
    };
    auto rule = [&](std::string id, std::string featureName, int x, int z, std::string y) {
        WriteFile(
            temp / ("feature_rules/" + id + ".json"),
            "{\"minecraft:feature_rules\":{\"description\":{\"identifier\":\"test:" + id +
                "\",\"places_feature\":\"test:" + featureName +
                "\"},\"conditions\":{\"placement_pass\":\"surface_pass\",\"minecraft:biome_filter\":{\"test\":\"has_biome_tag\",\"value\":\"test_biome\"}},\"distribution\":{\"iterations\":1,\"x\":" +
                std::to_string(x) + ",\"y\":" + y + ",\"z\":" + std::to_string(z) + "}}}");
    };
    feature(
        "plant", "growing_plant_feature",
        R"("height_distribution":[[{"range_min":3,"range_max":3},1]],"growth_direction":"DOWN","body_blocks":[["minecraft:pale_hanging_moss",1]],"head_blocks":[[{"name":"minecraft:pale_hanging_moss","states":{"tip":true}},1]])");
    feature("ceiling", "snap_to_surface_feature",
            R"("feature_to_snap":"test:plant","surface":"ceiling","vertical_search_range":6)");
    rule("a", "ceiling", 2, 2, "66");
    feature(
        "attached", "single_block_feature",
        R"("places_block":"minecraft:gold_block","may_attach_to":{"min_sides_must_attach":1,"bottom":"minecraft:stone"})");
    rule("b", "attached", 4, 4, "\"query.heightmap(variable.worldx, variable.worldz)\"");
    feature("template", "structure_template_feature",
            R"("structure_name":"test:fixture","ground_level":0,"adjustment_radius":0)");
    rule("c", "template", 6, 6, "64");
    feature(
        "lichen", "multiface_feature",
        R"("places_block":"minecraft:glow_lichen","can_place_on":["minecraft:stone"],"can_place_on_wall":true,"search_range":1,"chance_of_spreading":0)");
    rule("e", "lichen", 10, 10, "64");
    rule("e_solid", "lichen", 1, 1, "63");
    feature(
        "geode", "geode_feature",
        R"("filler":"minecraft:air","inner_layer":"minecraft:amethyst_block","alternate_inner_layer":"minecraft:budding_amethyst","middle_layer":"minecraft:calcite","outer_layer":"minecraft:smooth_basalt","inner_placements":["minecraft:amethyst_cluster"],"min_outer_wall_distance":5,"max_outer_wall_distance":5,"min_distribution_points":3,"max_distribution_points":3,"min_point_offset":1,"max_point_offset":1,"max_radius":16,"generate_crack_chance":0,"noise_multiplier":0.025,"use_potential_placements_chance":1,"use_alternate_layer0_chance":0.4,"placements_require_layer0_alternate":true,"invalid_blocks_threshold":0)");
    rule("f", "geode", 0, 8, "-30");
    feature(
        "unsupported", "scatter_feature",
        R"json("places_feature":"test:attached","iterations":"math.sin(variable.worldx)","x":0,"y":0,"z":0)json");
    rule("d", "unsupported", 12, 12, "64");
    auto root = nbt::Value::Make(nbt::Compound);
    root.SetInt("format_version", 1);
    root.Set("size", List(nbt::Int, {Int(2), Int(1), Int(1)}));
    auto st = nbt::Value::Make(nbt::Compound);
    st.Set("block_indices",
           List(nbt::List, {List(nbt::Int, {Int(0), Int(1)}), List(nbt::Int, {Int(-1), Int(-1)})}));
    st.Set("entities", List(nbt::Compound, {}));
    auto pal = nbt::Value::Make(nbt::Compound), def = nbt::Value::Make(nbt::Compound);
    def.Set("block_palette",
            List(nbt::Compound, {Block("minecraft:diamond_block"), Block("minecraft:gold_block")}));
    def.Set("block_position_data", nbt::Value::Make(nbt::Compound));
    pal.Set("default", std::move(def));
    st.Set("palette", std::move(pal));
    root.Set("structure", std::move(st));
    std::vector<uint8_t> bytes;
    nbt::Write(root, nbt::Encoding::LittleEndian, bytes);
    {
        std::ofstream f(temp / "structures/test/fixture.mcstructure", std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    }
    WriteFile(
        temp / "feature_rules/sediment.json",
        R"({"minecraft:feature_rules":{"description":{"identifier":"test:sediment","places_feature":"minecraft:gravel_feature"},"conditions":{"placement_pass":"surface_pass","minecraft:biome_filter":{"test":"has_biome_tag","value":"test_biome"}},"distribution":{"iterations":1,"x":12,"y":65,"z":3}}})");
    feature(
        "tree", "tree_feature",
        R"("trunk":{"trunk_height":{"range_min":4,"range_max":5},"trunk_block":"minecraft:oak_log"},"canopy":{"leaf_block":"minecraft:oak_leaves"},"may_grow_on":["minecraft:grass_block"],"may_replace":["minecraft:air","minecraft:oak_leaves"])");
    rule("tree", "tree", 4, 12, "64");
    for (auto [id, name, x] : std::array<std::tuple<const char*, const char*, int>, 2>{
             {{"kelp", "kelp_feature", 12}, {"grass", "taller_seagrass_feature", 13}}}) {
        WriteFile(
            temp / (std::string("feature_rules/") + id + ".json"),
            "{\"minecraft:feature_rules\":{\"description\":{\"identifier\":\"test:" + std::string(id) +
                "\",\"places_feature\":\"minecraft:" + name +
                "\"},\"conditions\":{\"placement_pass\":\"surface_pass\",\"minecraft:biome_filter\":{\"test\":\"has_biome_tag\",\"value\":\"test_biome\"}},\"distribution\":{\"iterations\":1,\"x\":" +
                std::to_string(x) + ",\"y\":126,\"z\":12}}}");
    }
    auto pack = Pack::Load(temp.string(), error);
    if (!pack) {
        std::cerr << error;
        return 2;
    }
    FeatureDecorator decorator(42, *pack);
    if (decorator.RuleCount() != 10 || decorator.UnsupportedRuleCount() != 1 ||
        decorator.NativeTemplateCount() != 1) {
        std::cerr << "compiled " << decorator.RuleCount() << " rejected " << decorator.UnsupportedRuleCount()
                  << " templates " << decorator.NativeTemplateCount() << '\n';
        return 3;
    }
    auto stone = Blocks::Get().Id("minecraft:stone");
    std::array<ChunkColumn, kDecorationArea> raw;
    const ChunkColumn* region[kDecorationArea]{};
    for (size_t i = 0; i < raw.size(); ++i) {
        region[i] = &raw[i];
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z) {
                raw[i].SetBiome(x, z, 0, 1);
                raw[i].Set(x, 63, z, stone);
                for (int y = -40; y <= -20; ++y)
                    raw[i].Set(x, y, z, stone);
            }
        raw[i].Set(2, 70, 2, stone);
        raw[i].Set(10, 64, 9, stone);
    }
    // A water-covered dirt floor must receive the native gravel disk, while
    // stone is preserved. The same rule on dry neighboring chunks is a no-op.
    auto& center = raw[DecorationSlot(0, 0)];
    const auto dirt = Blocks::Get().Id("minecraft:dirt"), water = Blocks::Get().Id("minecraft:water");
    for (int x = 10; x <= 14; ++x)
        for (int z = 1; z <= 5; ++z) {
            center.Set(x, 64, z, dirt);
            center.Set(x, 65, z, water);
        }
    center.Set(4, 63, 12, Blocks::Get().Id("minecraft:grass_block"));
    for (int x = 12; x <= 13; ++x)
        for (int y = 64; y <= 72; ++y)
            center.Set(x, y, 12, water);
    if (raw[DecorationSlot(0, 0)].DecorationBiomes() != std::vector<uint8_t>{1})
        return 10;
    auto out = raw[DecorationSlot(0, 0)].Clone();
    decorator.Decorate({0, 0}, region, out);
    const auto& blocks = Blocks::Get();
    auto check = [&](int x, int y, int z, std::string_view n) {
        auto b = out.Get(x, y, z);
        if (!blocks.NameIs(b, n)) {
            std::cerr << x << ',' << y << ',' << z << " expected " << n << " got " << blocks.NameOf(b)
                      << '\n';
            return false;
        }
        return true;
    };
    if (!check(2, 69, 2, "minecraft:pale_hanging_moss") || !check(2, 67, 2, "minecraft:pale_hanging_moss") ||
        !blocks.Flag(out.Get(2, 67, 2), "tip") || !check(4, 64, 4, "minecraft:gold_block") ||
        !check(6, 64, 6, "minecraft:diamond_block") || !check(7, 64, 6, "minecraft:gold_block"))
        return 4;
    if (!check(10, 64, 10, "minecraft:glow_lichen") ||
        blocks.Int(out.Get(10, 64, 10), "multi_face_direction_bits") != 16)
        return 5;
    // A sample inside stone may not escape through an adjacent cave opening.
    for (auto d : kHorizontal) {
        const auto at = IVec3{1, 63, 1} + Offset(d);
        if (blocks.NameIs(out.Get(at.x, at.y, at.z), "minecraft:glow_lichen"))
            return 29;
    }
    if (blocks.NameIs(out.Get(1, 64, 1), "minecraft:glow_lichen"))
        return 29;
    if (!check(12, 64, 3, "minecraft:gravel") || !check(14, 64, 3, "minecraft:gravel") ||
        !check(12, 63, 3, "minecraft:stone") || !check(12, 65, 3, "minecraft:water"))
        return 11;
    for (int y = 64; y <= 67; ++y)
        if (!check(4, y, 12, "minecraft:oak_log"))
            return 12;
    if (!check(4, 63, 12, "minecraft:dirt"))
        return 13;
    for (int y = 64; y <= 66; ++y)
        if (!check(12, y, 12, "minecraft:kelp") || !waterlog::IsWater(out.GetLiquid(12, y, 12)))
            return 14;
    if (!check(13, 64, 12, "minecraft:seagrass") || !waterlog::IsWater(out.GetLiquid(13, 64, 12)))
        return 15;
    // Geode originates on the west chunk edge. It must include all materials,
    // expose an interior, and produce buds attached to budding amethyst.
    std::array<int, 6> counts{};
    constexpr const char* geodeBlocks[] = {
        "minecraft:air",     "minecraft:amethyst_block", "minecraft:budding_amethyst",
        "minecraft:calcite", "minecraft:smooth_basalt",  "minecraft:amethyst_cluster"};
    for (int x = 0; x < 8; ++x)
        for (int z = 1; z < 16; ++z)
            for (int y = -38; y <= -22; ++y) {
                auto b = out.Get(x, y, z);
                for (int i = 0; i < 6; ++i)
                    if (blocks.NameIs(b, geodeBlocks[i]))
                        ++counts[i];
                if (blocks.NameIs(b, "minecraft:amethyst_cluster")) {
                    const auto* face = blocks.Text(b, "minecraft:block_face");
                    bool attached = false;
                    if (face)
                        for (auto d : kAllDirections)
                            if (*face == DirectionName(d)) {
                                auto q = IVec3{x, y, z} - Offset(d);
                                if (q.x >= 0 && q.x < 16 && q.z >= 0 && q.z < 16)
                                    attached =
                                        blocks.NameIs(out.Get(q.x, q.y, q.z), "minecraft:budding_amethyst");
                                else
                                    attached = true;
                            }
                    if (!attached) {
                        std::cerr << "unattached geode bud\n";
                        return 7;
                    }
                }
            }
    if (!std::ranges::all_of(counts,
                             [](int n) {
                                 return n > 0;
                             }) ||
        !check(0, -30, 8, "minecraft:air")) {
        std::cerr << "missing geode layers\n";
        return 8;
    }
    auto second = raw[DecorationSlot(0, 0)].Clone();
    decorator.Decorate({0, 0}, region, second);
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = -40; y <= -20; ++y)
                if (out.Get(x, y, z) != second.Get(x, y, z))
                    return 9;
    const auto stairs = blocks.IdWith("minecraft:oak_stairs", {{"minecraft:corner", std::string("none")},
                                                               {"upside_down_bit", false},
                                                               {"weirdo_direction", int32_t(0)}});
    const auto rotated = RotateBlock(stairs, 1);
    const auto rail = blocks.IdWith("minecraft:rail", {{"rail_direction", int32_t(6)}});
    const auto lichen = blocks.IdWith("minecraft:glow_lichen", {{"multi_face_direction_bits", int32_t(17)}});
    if (blocks.Int(rotated, "weirdo_direction") != 2 || RotateBlock(rotated, 3) != stairs ||
        blocks.Int(RotateBlock(rail, 1), "rail_direction") != 7 ||
        RotateBlock(RotateBlock(rail, 1), 3) != rail ||
        blocks.Int(RotateBlock(lichen, 1), "multi_face_direction_bits") != 33 ||
        !(RotateBlock(blocks.Flooded(lichen), 1) & kFloodedBit))
        return 6;
    ChunkColumn placed;
    placed.Set(1, 64, 1, water);
    waterlog::SetGenerated(placed, 1, 64, 1, stairs);
    if (!waterlog::IsWater(placed.GetLiquid(1, 64, 1)))
        return 16;
    waterlog::SetGenerated(placed, 1, 64, 1, stone);
    if (placed.Get(1, 64, 1) != stone || placed.GetLiquid(1, 64, 1) != 0)
        return 17;
    waterlog::SetGenerated(placed, 1, 64, 1, stairs, true);
    if (!waterlog::IsWater(placed.GetLiquid(1, 64, 1)))
        return 18;
    waterlog::SetGenerated(placed, 1, 64, 1, stairs, false);
    if (placed.GetLiquid(1, 64, 1) != 0)
        return 19;
    // Independent synthetic pack: the declared plains grass count expression
    // must compile, and the large-dripstone feature must grow solid rock rather
    // than dispatching to the pointed-dripstone cluster implementation.
    const auto cavePackDir = temp / "cave_pack";
    for (auto folder : {"biomes", "features", "feature_rules"})
        fs::create_directories(cavePackDir / folder);
    WriteFile(cavePackDir / "biomes/plains.biome.json",
              R"({"minecraft:biome":{"components":{"minecraft:tags":{"tags":["test_biome"]}}}})");
    WriteFile(
        cavePackDir / "features/marker.json",
        R"({"minecraft:single_block_feature":{"description":{"identifier":"test:marker"},"places_block":"minecraft:gold_block"}})");
    WriteFile(
        cavePackDir / "feature_rules/grass_count.json",
        R"json({"minecraft:feature_rules":{"description":{"identifier":"test:grass_count","places_feature":"test:marker"},"conditions":{"placement_pass":"surface_pass","minecraft:biome_filter":{"test":"has_biome_tag","value":"test_biome"}},"distribution":{"iterations":"(query.noise((variable.originx+8)/200.0,(variable.originz+8)/200.0)<-0.8)?5:10","x":0,"y":110,"z":0}}})json");
    WriteFile(
        cavePackDir / "features/acacia.json",
        R"({"minecraft:tree_feature":{"description":{"identifier":"test:acacia"},"acacia_trunk":{"trunk_height":{"base":5},"trunk_block":"minecraft:acacia_log","trunk_lean":{"lean_height":2,"lean_steps":1,"allow_diagonal_growth":false},"branches":{"branch_chance":100,"branch_length":2,"branch_position":2,"branch_canopy":{"acacia_canopy":{"canopy_size":2,"leaf_block":"minecraft:acacia_leaves"}}}},"acacia_canopy":{"canopy_size":3,"leaf_block":"minecraft:acacia_leaves"},"may_grow_on":["minecraft:grass_block"],"may_replace":["minecraft:air","minecraft:acacia_leaves"]}})");
    WriteFile(
        cavePackDir / "feature_rules/acacia.json",
        R"({"minecraft:feature_rules":{"description":{"identifier":"test:acacia","places_feature":"test:acacia"},"conditions":{"placement_pass":"surface_pass","minecraft:biome_filter":{"test":"has_biome_tag","value":"test_biome"}},"distribution":{"iterations":1,"x":8,"y":64,"z":8}}})");
    WriteFile(
        cavePackDir / "feature_rules/solid_dripstone.json",
        R"({"minecraft:feature_rules":{"description":{"identifier":"test:solid_dripstone","places_feature":"minecraft:large_dripstone_feature"},"conditions":{"placement_pass":"surface_pass","minecraft:biome_filter":{"test":"has_biome_tag","value":"test_biome"}},"distribution":{"iterations":1,"x":8,"y":-5,"z":8}}})");
    auto cavePack = Pack::Load(cavePackDir.string(), error);
    if (!cavePack) {
        std::cerr << error << '\n';
        return 24;
    }
    FeatureDecorator caves(42, *cavePack);
    if (caves.RuleCount() != 3 || caves.UnsupportedRuleCount() != 0)
        return 25;
    std::array<ChunkColumn, kDecorationArea> caveRaw;
    const ChunkColumn* caveRegion[kDecorationArea]{};
    for (size_t i = 0; i < caveRaw.size(); ++i) {
        caveRegion[i] = &caveRaw[i];
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z) {
                caveRaw[i].SetBiome(x, z, 0, 1);
                caveRaw[i].Set(x, -20, z, stone);
                caveRaw[i].Set(x, 10, z, stone);
                caveRaw[i].Set(x, 63, z, blocks.Id("minecraft:grass_block"));
            }
    }
    auto caveOut = caveRaw[DecorationSlot(0, 0)].Clone();
    auto caveRepeat = caveRaw[DecorationSlot(0, 0)].Clone();
    caves.Decorate({0, 0}, caveRegion, caveOut);
    caves.Decorate({0, 0}, caveRegion, caveRepeat);
    int solidDripstone = 0;
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = -20; y <= 10; ++y) {
                const auto b = caveOut.Get(x, y, z);
                if (b != caveRepeat.Get(x, y, z))
                    return 26;
                if (y > -20 && y < 10 && blocks.NameIs(b, "minecraft:dripstone_block"))
                    ++solidDripstone;
                if (blocks.NameIs(b, "minecraft:pointed_dripstone"))
                    return 27;
            }
    if (solidDripstone < 1)
        return 28;
    int acaciaLogs = 0, acaciaLeaves = 0, leaned = 0;
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 64; y <= 74; ++y) {
                const auto b = caveOut.Get(x, y, z);
                if (b != caveRepeat.Get(x, y, z))
                    return 30;
                if (blocks.NameIs(b, "minecraft:acacia_log")) {
                    ++acaciaLogs;
                    if (x != 8 || z != 8)
                        ++leaned;
                }
                if (blocks.NameIs(b, "minecraft:acacia_leaves"))
                    ++acaciaLeaves;
            }
    if (acaciaLogs != 7 || leaned < 3 || acaciaLeaves < 20 ||
        !blocks.NameIs(caveOut.Get(8, 63, 8), "minecraft:dirt")) {
        std::cerr << "Acacia geometry: " << acaciaLogs << " logs, " << leaned << " leaned, " << acaciaLeaves
                  << " leaves\n";
        return 31;
    }
    std::cout << "Acacia lean, branch and canopy replay passed\n";
    std::cout << "Solid cave formations, plains noise iteration expression, deterministic replay passed ("
              << solidDripstone << " solid blocks)\n";
    std::cout
        << "Ore exposure RNG, trees, aquatic plants, structure fluid layers, native structure palette, heightmap, attachments, ceiling growth, multiface, geode, underwater sediment, rotation and unsupported expression rejection passed\n";
    return 0;
}
