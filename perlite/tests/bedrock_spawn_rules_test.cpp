#include "world/level/levelgen/bedrock/SpawnRules.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace perlin::server::bedrock;
namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " << #c << '\n';                                     \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

static void Write(const fs::path& root, const char* path, const char* contents) {
    const auto file = root / path;
    fs::create_directories(file.parent_path());
    std::ofstream(file) << contents;
}
int main() {
    const auto root = fs::temp_directory_path() /
                      ("perlite-spawn-rules-" +
                       std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Write(
        root, "biomes/plains.biome.json",
        R"({"minecraft:biome":{"components":{"minecraft:tags":{"tags":["animal","monster","overworld","plains"]}}}})");
    Write(
        root, "biomes/deep_dark.biome.json",
        R"({"minecraft:biome":{"components":{"minecraft:tags":{"tags":["deep_dark","overworld","caves"]}}}})");
    Write(
        root, "biomes/ocean.biome.json",
        R"({"minecraft:biome":{"components":{"minecraft:tags":{"tags":["ocean","monster","overworld"]}}}})");
    Write(
        root, "spawn_rules/cow.json",
        R"({"minecraft:spawn_rules":{"description":{"identifier":"minecraft:cow","population_control":"animal"},"conditions":[{"minecraft:spawns_on_surface":{},"minecraft:spawns_on_block_filter":"minecraft:grass_block","minecraft:brightness_filter":{"min":7,"max":15},"minecraft:weight":{"default":8},"minecraft:herd":{"min_size":2,"max_size":3},"minecraft:biome_filter":{"test":"has_biome_tag","value":"animal"}}]}})");
    Write(
        root, "spawn_rules/zombie.json",
        R"({"minecraft:spawn_rules":{"description":{"identifier":"minecraft:zombie","population_control":"monster"},"conditions":[{"minecraft:spawns_on_surface":{},"minecraft:spawns_underground":{},"minecraft:difficulty_filter":{"min":"easy","max":"hard"},"minecraft:brightness_filter":{"min":0,"max":7},"minecraft:weight":{"default":100},"minecraft:permute_type":[{"weight":95},{"weight":5,"entity_type":"minecraft:zombie_villager_v2"}],"minecraft:biome_filter":{"all_of":[{"test":"has_biome_tag","value":"monster"},{"test":"has_biome_tag","operator":"!=","value":"deep_dark"}]}},{"minecraft:biome_filter":{"none_of":[{"test":"unsupported","value":"foo"}]},"minecraft:spawns_on_surface":{}}]}})");
    Write(
        root, "spawn_rules/squid.json",
        R"({"minecraft:spawn_rules":{"description":{"identifier":"minecraft:squid","population_control":"animal"},"conditions":[{"minecraft:spawns_on_surface":{},"minecraft:spawns_underwater":{},"minecraft:distance_filter":{"min":12,"max":32},"minecraft:height_filter":{"min":0,"max":64},"minecraft:biome_filter":{"test":"has_biome_tag","value":"ocean"}}]}})");
    std::string error;
    auto p = Pack::Load(root.string(), error);
    CHECK(p != nullptr);
    if (!p) {
        fs::remove_all(root);
        return 1;
    }
    SpawnRules rules(*p);
    CHECK(rules.Size() == 3);
    CHECK(rules.Unsupported() == 1);
    CHECK(rules.Candidates(1).size() == 2);
    CHECK(rules.Candidates(0).size() == 2);
    CHECK(rules.Candidates(190).empty());
    SpawnRules::Context ctx{1, 64, 15, 1, true, false, 24, "minecraft:grass_block"};
    const auto find = [&](int biome, const char* name) -> const SpawnRules::Rule* {
        for (auto i : rules.Candidates(biome))
            if (rules.At(i).type == name)
                return &rules.At(i);
        return nullptr;
    };
    auto cow = find(1, "minecraft:cow");
    auto zombie = find(1, "minecraft:zombie");
    auto squid = find(0, "minecraft:squid");
    CHECK(cow && zombie && squid);
    if (cow && zombie && squid) {
        CHECK(cow->weight == 8 && cow->minCount == 2 && cow->maxCount == 3);
        CHECK(cow->Matches(ctx));
        CHECK(!zombie->Matches(ctx));
        ctx.ground = "minecraft:stone";
        CHECK(!cow->Matches(ctx));
        ctx.ground = "minecraft:grass_block";
        ctx.brightness = 0;
        CHECK(zombie->Matches(ctx));
        CHECK(!cow->Matches(ctx));
        ctx.difficulty = 0;
        CHECK(!zombie->Matches(ctx));
        ctx.difficulty = 2;
        ctx.surface = false;
        CHECK(zombie->Matches(ctx));
        CHECK(!cow->Matches(ctx));
        ctx.surface = true;
        ctx.underwater = true;
        ctx.y = 55;
        ctx.playerDistance = 20;
        CHECK(squid->Matches(ctx));
        ctx.playerDistance = 33;
        CHECK(!squid->Matches(ctx));
        ctx.playerDistance = 20;
        ctx.y = -1;
        CHECK(!squid->Matches(ctx));
        CHECK(squid->category == SpawnRules::Category::Water);
        CHECK(zombie->variants.size() == 2);
        std::mt19937 random(1);
        int variants = 0;
        for (int i = 0; i < 1000; ++i)
            variants += zombie->ChooseType(random) == "minecraft:zombie_villager_v2";
        CHECK(variants > 20 && variants < 80);
    }
    fs::remove_all(root);
    std::cout << "Spawn rules: " << failures << " failure(s)\n";
    return failures ? 1 : 0;
}
