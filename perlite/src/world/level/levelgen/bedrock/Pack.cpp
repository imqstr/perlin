#include "world/level/levelgen/bedrock/Pack.hpp"
#include "world/level/levelgen/bedrock/Biomes.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace perlin::server::bedrock {

    namespace fs = std::filesystem;

    namespace {
        bool ReadJson(const fs::path& path, json::Value& out) {
            std::ifstream in(path, std::ios::binary);
            if (!in)
                return false;
            std::stringstream ss;
            ss << in.rdbuf();
            // Behavior pack documents use JSON with comments and trailing commas. Keep
            // the network JSON parser strict; normalize only these trusted local assets.
            const std::string text = ss.str();
            std::string clean;
            clean.reserve(text.size());
            bool quoted = false;
            for (size_t i = 0; i < text.size(); ++i) {
                char ch = text[i];
                if (quoted) {
                    clean += ch;
                    if (ch == '\\' && i + 1 < text.size())
                        clean += text[++i];
                    else if (ch == '"')
                        quoted = false;
                } else if (ch == '"') {
                    clean += ch;
                    quoted = true;
                } else if (ch == '/' && i + 1 < text.size() && text[i + 1] == '/') {
                    while (i + 1 < text.size() && text[i + 1] != '\n')
                        ++i;
                    clean += ' ';
                } else if (ch == '/' && i + 1 < text.size() && text[i + 1] == '*') {
                    i += 2;
                    while (i + 1 < text.size() && !(text[i] == '*' && text[i + 1] == '/'))
                        ++i;
                    if (i + 1 == text.size())
                        return false;
                    ++i;
                    clean += ' ';
                } else
                    clean += ch;
            }
            std::string normalized;
            normalized.reserve(clean.size());
            quoted = false;
            for (size_t i = 0; i < clean.size(); ++i) {
                const char ch = clean[i];
                if (quoted) {
                    normalized += ch;
                    if (ch == '\\' && i + 1 < clean.size())
                        normalized += clean[++i];
                    else if (ch == '"')
                        quoted = false;
                } else if (ch == '"') {
                    normalized += ch;
                    quoted = true;
                } else if (ch == ',') {
                    const auto next = clean.find_first_not_of(" \r\n\t", i + 1);
                    if (next == std::string::npos || (clean[next] != ']' && clean[next] != '}'))
                        normalized += ch;
                } else
                    normalized += ch;
            }
            return json::Parse(normalized, out);
        }

        // Identifier of a feature or rule document: the description identifier inside its one top-level object.
        std::string Identifier(const json::Value& doc) {
            for (const auto& [key, body] : doc.members)
                if (key != "format_version" && body.IsObject()) {
                    const std::string id = body["description"]["identifier"].String();
                    if (!id.empty())
                        return id;
                }
            return {};
        }

        void LoadFolder(const fs::path& dir, std::map<std::string, json::Value>& into) {
            std::error_code ec;
            if (!fs::is_directory(dir, ec))
                return;
            std::vector<fs::path> files;
            for (const auto& entry : fs::recursive_directory_iterator(dir, ec))
                if (entry.is_regular_file() && entry.path().extension() == ".json")
                    files.push_back(entry.path());
            std::sort(files.begin(), files.end());
            for (const auto& path : files) {
                json::Value doc;
                if (!ReadJson(path, doc))
                    continue;
                std::string id = Identifier(doc);
                if (id.empty())
                    continue;
                into[id] = std::move(doc);
            }
        }
    }

    // Independently authored gameplay parameters. These definitions are constructed in memory;
    // no vanilla pack, game executable, or cached file is consulted.
    std::shared_ptr<const Pack> Pack::Builtin() {
        using V = json::Value;
        auto pack = std::make_shared<Pack>();
        const auto str = [](std::string_view s) {
            V v;
            v.kind = V::Kind::String;
            v.text = s;
            return v;
        };
        const auto num = [](double n) {
            V v;
            v.kind = V::Kind::Number;
            v.number = n;
            return v;
        };
        const auto boolean = [](bool b) {
            V v;
            v.kind = V::Kind::Bool;
            v.boolean = b;
            return v;
        };
        const auto obj = [](std::initializer_list<std::pair<std::string, V>> fields) {
            V v;
            v.kind = V::Kind::Object;
            for (const auto& [k, x] : fields)
                v.members[k] = x;
            return v;
        };
        const auto array = [](std::initializer_list<V> values) {
            V v;
            v.kind = V::Kind::Array;
            v.items = values;
            return v;
        };
        const auto names = [&](std::initializer_list<std::string_view> values) {
            V v = array({});
            for (auto x : values)
                v.items.push_back(str(x));
            return v;
        };
        for (int i = 0; i < kBiomeTableSize; ++i) {
            const auto& b = kBiomeTable[i];
            const std::string_view n = b.name;
            const bool ocean = n.contains("ocean"), river = n.contains("river"), swamp = n.contains("swamp"),
                       mesa = n.contains("badlands");
            const bool snow = n.contains("snowy") || n.contains("frozen") || n == "ice_spikes" ||
                              n == "grove" || n == "jagged_peaks";
            const bool sand =
                n == "desert" || n.contains("beach") || n == "warm_ocean" || n.contains("lukewarm_ocean");
            const bool cave = n.contains("caves") || n == "deep_dark";
            const bool stone = n == "stony_peaks" || n == "stony_shore" || n == "windswept_gravelly_hills";
            const bool forest = n.contains("forest") || n.contains("taiga") || n.contains("jungle") ||
                                n == "grove" || n == "cherry_grove" || n == "pale_garden";
            const char* top = mesa                                              ? "red_sand"
                              : sand                                            ? "sand"
                              : stone                                           ? "stone"
                              : n == "mushroom_fields"                          ? "mycelium"
                              : n == "mangrove_swamp"                           ? "mud"
                              : n.contains("old_growth") && n.contains("taiga") ? "podzol"
                              : n == "snowy_slopes" || n == "frozen_peaks" || n == "jagged_peaks"
                                  ? "snow"
                                  : "grass_block";
            const char* mid = mesa                    ? "hardened_clay"
                              : sand                  ? "sandstone"
                              : stone                 ? "stone"
                              : n == "mangrove_swamp" ? "mud"
                                                      : "dirt";
            const double temp = snow                    ? -.2
                                : n == "desert" || mesa ? 2.0
                                : n.contains("savanna") ? 1.2
                                : n.contains("jungle")  ? .95
                                : n.contains("taiga")   ? .25
                                                        : .8;
            V tags = names({n, b.pack});
            auto tag = [&](std::string_view t) {
                tags.items.push_back(str(t));
            };
            if (b.generated)
                tag("overworld");
            if (ocean)
                tag("ocean");
            if (river)
                tag("river");
            if (forest)
                tag("forest");
            if (snow)
                tag("cold");
            if (cave)
                tag("cave");
            if (!ocean && !river && !cave && b.generated)
                tag("land");
            if (n == "plains" || n == "sunflower_plains" || n == "meadow")
                tag("grassland");
            if (n.contains("jungle"))
                tag("jungle");
            if (n.contains("taiga") || n == "grove")
                tag("conifer");
            if (n.contains("birch"))
                tag("birch");
            if (n.contains("savanna"))
                tag("savanna");
            if (swamp)
                tag("swamp");
            if (mesa)
                tag("badlands");
            if (!snow && !sand && !mesa && !ocean && !river && !cave && b.generated &&
                n != "mushroom_fields" && n != "pale_garden" && !stone)
                tag("temperate_land");
            if (b.generated && n != "mushroom_fields" && n != "deep_dark")
                tag("hostile_overworld");
            if (n == "plains" || n == "sunflower_plains" || n.contains("savanna"))
                tag("horse_land");
            if (n.contains("peaks") || n == "snowy_slopes" || n == "grove" || n.contains("windswept"))
                tag("mountain");
            if (n == "warm_ocean" || n.contains("lukewarm_ocean"))
                tag("tropical_water");
            if (n == "ocean" || n == "deep_ocean" || n.contains("cold_ocean") || n.contains("lukewarm_ocean"))
                tag("cod_water");
            if (n.contains("cold_ocean") || n.contains("frozen_ocean") || river)
                tag("salmon_water");
            if (n == "forest" || n == "flower_forest" || n == "windswept_forest" || n == "dappled_forest" ||
                n == "sparse_jungle")
                tag("oak_woods");
            if (n == "plains" || n == "sunflower_plains" || n == "flower_forest" || n == "meadow" ||
                n == "cherry_grove")
                tag("flowers");
            V builder = obj({{"type", str(mesa            ? "minecraft:mesa"
                                          : swamp         ? "minecraft:swamp"
                                          : ocean && snow ? "minecraft:frozen_ocean"
                                                          : "minecraft:overworld")},
                             {"top_material", str(top)},
                             {"mid_material", str(mid)},
                             {"sea_floor_material", str(sand ? "sand" : "gravel")},
                             {"foundation_material", str("stone")},
                             {"sea_material", str("water")},
                             {"sea_floor_depth", num(3)},
                             {"max_puddle_depth_below_sea_level", num(1)},
                             {"bryce_pillars", boolean(n == "eroded_badlands")},
                             {"has_forest", boolean(n == "wooded_badlands")}});
            V components = obj({{"minecraft:climate", obj({{"temperature", num(temp)}})},
                                {"minecraft:tags", obj({{"tags", tags}})},
                                {"minecraft:surface_builder", obj({{"builder", builder}})}});
            if (ocean && snow)
                components.members["minecraft:partially_frozen"] = obj({});
            pack->biomes[b.pack] = obj({{"minecraft:biome", obj({{"components", components}})}});
        }
        const auto filter = [&](std::string_view t) {
            return obj({{"test", str("has_biome_tag")}, {"value", str(t)}});
        };
        const auto extent = [&](int a, int b) {
            return obj({{"distribution", str("uniform")}, {"extent", array({num(a), num(b)})}});
        };
        const auto rule = [&](std::string id, std::string feature, std::string_view tag,
                              std::string_view pass, int count, V y, double chance = 100) {
            pack->featureRules[id] =
                obj({{"minecraft:feature_rules",
                      obj({{"description", obj({{"identifier", str(id)}, {"places_feature", str(feature)}})},
                           {"conditions",
                            obj({{"placement_pass", str(pass)}, {"minecraft:biome_filter", filter(tag)}})},
                           {"distribution", obj({{"iterations", num(count)},
                                                 {"x", extent(0, 16)},
                                                 {"z", extent(0, 16)},
                                                 {"y", y},
                                                 {"coordinate_eval_order", str("xzy")},
                                                 {"scatter_chance", num(chance)}})}})}});
        };
        // Separate upper and lower stone variants, using the existing native vein generator.
        const auto ore = [&](std::string_view name, int size, int tries, int lo, int hi, double discard = 0,
                             std::string_view biome = "overworld") {
            std::string id = "perlite:" + std::string(name);
            std::string block = "minecraft:" + std::string(name);
            std::string deep = "minecraft:deepslate_" + std::string(name);
            V replacements =
                array({obj({{"places_block", str(block)},
                            {"may_replace", names({"minecraft:stone", "minecraft:granite",
                                                   "minecraft:diorite", "minecraft:andesite"})}}),
                       obj({{"places_block", str(deep)},
                            {"may_replace", names({"minecraft:deepslate", "minecraft:tuff"})}})});
            pack->features[id] =
                obj({{"minecraft:ore_feature", obj({{"description", obj({{"identifier", str(id)}})},
                                                    {"count", num(size)},
                                                    {"discard_chance_on_air_exposure", num(discard)},
                                                    {"replace_rules", replacements}})}});
            rule(id + "_" + std::string(biome) + "_rule", id, biome, "underground_pass", tries,
                 extent(lo, hi));
        };
        ore("coal_ore", 17, 20, 0, 256);
        ore("iron_ore", 9, 14, -64, 72);
        ore("copper_ore", 10, 12, -16, 112);
        ore("gold_ore", 9, 4, -64, 32, .5);
        ore("redstone_ore", 8, 8, -64, 16);
        ore("diamond_ore", 7, 6, -64, 16, .5);
        ore("lapis_ore", 7, 4, -64, 64);
        ore("emerald_ore", 3, 5, -16, 256, 0, "mountain");
        rule("perlite:badlands_extra_gold", "perlite:gold_ore", "badlands", "underground_pass", 20,
             extent(32, 128));
        const auto tree = [&](std::string_view wood, int lo, int hi, std::string_view tag, int tries,
                              bool conifer = false) {
            const std::string id = "perlite:" + std::string(wood) + "_tree";
            const std::string log = "minecraft:" + std::string(wood) + "_log",
                              leaf = "minecraft:" + std::string(wood) + "_leaves";
            V t = obj(
                {{"description", obj({{"identifier", str(id)}})},
                 {"trunk", obj({{"trunk_block", str(log)},
                                {"trunk_height", obj({{"range_min", num(lo)}, {"range_max", num(hi)}})}})},
                 {conifer ? "spruce_canopy" : "canopy", obj({{"leaf_block", str(leaf)}})},
                 {"may_grow_on", names({"minecraft:grass_block", "minecraft:dirt", "minecraft:podzol",
                                        "minecraft:coarse_dirt", "minecraft:moss_block"})},
                 {"may_replace", names({"minecraft:air", "minecraft:short_grass", "minecraft:fern",
                                        "minecraft:snow_layer", leaf})}});
            pack->features[id] = obj({{"minecraft:tree_feature", t}});
            rule(id + "_" + std::string(tag), id, tag, "surface_pass", tries,
                 str("query.above_top_solid(variable.worldx,variable.worldz)"));
        };
        tree("oak", 4, 7, "oak_woods", 5);
        tree("birch", 5, 7, "birch", 6);
        tree("spruce", 6, 12, "conifer", 8, true);
        tree("jungle", 7, 13, "jungle", 8);
        tree("acacia", 5, 8, "savanna", 2);
        tree("cherry", 5, 8, "cherry_grove", 5);
        tree("dark_oak", 5, 8, "dark_forest", 7);
        rule("perlite:oak_grassland", "perlite:oak_tree", "grassland", "surface_pass", 1,
             str("query.above_top_solid(variable.worldx,variable.worldz)"), 12);
        const auto single = [&](std::string_view block, std::string_view tag, int tries) {
            const std::string id = "perlite:" + std::string(block);
            pack->features[id] = obj({{"minecraft:single_block_feature",
                                       obj({{"description", obj({{"identifier", str(id)}})},
                                            {"places_block", str("minecraft:" + std::string(block))},
                                            {"may_replace", names({"minecraft:air"})},
                                            {"enforce_survivability_rules", boolean(true)}})}});
            rule(id + "_" + std::string(tag), id, tag, "after_surface_pass", tries,
                 str("query.above_top_solid(variable.worldx,variable.worldz)"));
        };
        single("short_grass", "temperate_land", 22);
        single("fern", "conifer", 8);
        single("dandelion", "grassland", 4);
        single("poppy", "temperate_land", 3);
        single("blue_orchid", "swamp", 5);
        single("azure_bluet", "flowers", 4);
        single("oxeye_daisy", "flowers", 4);
        single("cornflower", "flowers", 3);
        single("allium", "flower_forest", 4);
        single("lily_of_the_valley", "forest", 2);
        const auto surface = [&](std::string_view f, std::string_view tag, int count, double chance = 100) {
            rule("perlite:" + std::string(f) + "_" + std::string(tag),
                 "minecraft:" + std::string(f) + "_feature", tag, "surface_pass", count,
                 str("query.above_top_solid(variable.worldx,variable.worldz)"), chance);
        };
        surface("cactus", "desert", 7);
        surface("dead_bush", "desert", 5);
        surface("reeds", "river", 6);
        surface("reeds", "swamp", 6);
        surface("bamboo", "bamboo_jungle", 18);
        surface("melon", "jungle", 3, 25);
        surface("pumpkin", "grassland", 3, 8);
        surface("sweet_berry_bush", "conifer", 6, 30);
        surface("huge_mushroom", "mushroom_fields", 8);
        surface("seagrass", "ocean", 30);
        surface("kelp", "ocean", 12);
        surface("pickle", "warm_ocean", 8);
        surface("sand", "ocean", 2);
        surface("clay", "river", 2);
        surface("gravel", "ocean", 2);
        surface("brown_mushroom", "conifer", 3, 30);
        surface("red_mushroom", "dark_forest", 3, 25);
        surface("firefly_bush_cluster", "swamp", 4, 40);
        surface("leaf_litter", "oak_woods", 12);
        surface("dripleaf", "lush_caves", 3, 25);
        surface("seagrass", "river", 10);
        rule("perlite:dripstone", "minecraft:pointed_dripstone_feature", "dripstone_caves",
             "underground_pass", 64, extent(-48, 48));
        rule("perlite:moss", "minecraft:moss_vegetation_feature", "lush_caves", "underground_pass", 48,
             extent(-48, 48));
        // Native approximate Bedrock spawn conditions, independent of pack files.
        const auto spawn = [&](std::string_view name, std::string_view pop, std::string_view tag, int weight,
                               int lo, int hi, bool water = false,
                               std::initializer_list<std::string_view> ground = {}, int minY = -64,
                               int maxY = 319, int minLight = -1, int maxLight = -1,
                               bool undergroundOnly = false) {
            const std::string id = "minecraft:" + std::string(name);
            const bool hostile = pop == "monster";
            V c = obj({{"minecraft:biome_filter", filter(tag)},
                       {"minecraft:weight", obj({{"default", num(weight)}})},
                       {"minecraft:herd", obj({{"min_size", num(lo)}, {"max_size", num(hi)}})},
                       {"minecraft:brightness_filter", obj({{"min", num(minLight >= 0      ? minLight
                                                                        : hostile || water ? 0
                                                                                           : 9)},
                                                            {"max", num(maxLight >= 0 ? maxLight
                                                                        : hostile     ? 7
                                                                                      : 15)}})},
                       {"minecraft:height_filter", obj({{"min", num(minY)}, {"max", num(maxY)}})}});
            if (!undergroundOnly)
                c.members["minecraft:spawns_on_surface"] = obj({});
            if (hostile || water || undergroundOnly)
                c.members["minecraft:spawns_underground"] = obj({});
            if (water)
                c.members["minecraft:spawns_underwater"] = obj({});
            if (ground.size())
                c.members["minecraft:spawns_on_block_filter"] = names(ground);
            else if (pop == "animal" && !water)
                c.members["minecraft:spawns_on_block_filter"] = names(
                    {"minecraft:grass_block", "minecraft:podzol", "minecraft:snow", "minecraft:snow_layer"});
            auto& doc = pack->spawnRules[id];
            if (!doc.IsObject())
                doc = obj(
                    {{"minecraft:spawn_rules",
                      obj({{"description", obj({{"identifier", str(id)}, {"population_control", str(pop)}})},
                           {"conditions", array({})}})}});
            doc.members["minecraft:spawn_rules"].members["conditions"].items.push_back(std::move(c));
        };
        spawn("pig", "animal", "temperate_land", 10, 2, 4);
        spawn("cow", "animal", "temperate_land", 8, 2, 4);
        spawn("sheep", "animal", "temperate_land", 12, 2, 4);
        spawn("chicken", "animal", "temperate_land", 10, 2, 4);
        spawn("wolf", "animal", "conifer", 5, 2, 4);
        spawn("fox", "animal", "conifer", 8, 1, 3);
        spawn("rabbit", "animal", "desert", 4, 2, 3, false, {"minecraft:sand", "minecraft:sandstone"});
        spawn("rabbit", "animal", "cold", 8, 2, 3);
        spawn("rabbit", "animal", "flowers", 4, 2, 3);
        spawn("mooshroom", "animal", "mushroom_fields", 8, 2, 4, false, {"minecraft:mycelium"});
        spawn("horse", "animal", "horse_land", 5, 2, 4);
        spawn("donkey", "animal", "horse_land", 2, 1, 3);
        spawn("goat", "animal", "mountain", 5, 1, 3, false,
              {"minecraft:grass_block", "minecraft:stone", "minecraft:snow", "minecraft:snow_layer"}, 80);
        spawn("llama", "animal", "savanna", 4, 2, 4);
        spawn("llama", "animal", "windswept_hills", 4, 2, 4);
        spawn("armadillo", "animal", "savanna", 4, 1, 3);
        spawn("armadillo", "animal", "badlands", 4, 1, 3, false,
              {"minecraft:red_sand", "minecraft:hardened_clay", "minecraft:terracotta",
               "minecraft:grass_block"});
        spawn("ocelot", "animal", "jungle", 3, 1, 2);
        spawn("parrot", "animal", "jungle", 4, 1, 2);
        spawn("polar_bear", "animal", "snowy_plains", 2, 1, 2, false,
              {"minecraft:grass_block", "minecraft:snow", "minecraft:snow_layer", "minecraft:ice",
               "minecraft:packed_ice"});
        spawn("zombie", "monster", "hostile_overworld", 100, 1, 4);
        spawn("skeleton", "monster", "hostile_overworld", 80, 1, 4);
        spawn("creeper", "monster", "hostile_overworld", 80, 1, 3);
        spawn("spider", "monster", "hostile_overworld", 80, 1, 3);
        spawn("enderman", "monster", "hostile_overworld", 10, 1, 2);
        spawn("witch", "monster", "hostile_overworld", 5, 1, 1);
        spawn("husk", "monster", "desert", 80, 1, 3);
        spawn("stray", "monster", "snowy_plains", 65, 1, 3);
        spawn("bogged", "monster", "swamp", 40, 1, 3);
        spawn("bat", "ambient", "hostile_overworld", 10, 1, 2, false, {}, -64, 63, 0, 7, true);
        spawn("squid", "water_animal", "ocean", 10, 1, 4, true, {}, 30, 63);
        spawn("squid", "water_animal", "river", 6, 1, 3, true, {}, 30, 63);
        spawn("cod", "water_animal", "cod_water", 12, 3, 6, true, {}, 30, 63);
        spawn("salmon", "water_animal", "salmon_water", 12, 2, 5, true, {}, 30, 63);
        spawn("tropicalfish", "water_animal", "tropical_water", 18, 3, 8, true, {}, 30, 63);
        spawn("pufferfish", "water_animal", "tropical_water", 8, 1, 3, true, {}, 30, 63);
        spawn("glow_squid", "water_animal", "hostile_overworld", 10, 2, 4, true, {}, -64, 30, 0, 0, true);
        spawn("dolphin", "water_animal", "tropical_water", 4, 1, 2, true, {}, 45, 63);
        spawn("frog", "water_animal", "swamp", 5, 1, 3, true, {}, 50, 80);
        spawn("drowned", "monster", "ocean", 8, 1, 2, true, {}, -64, 63);
        spawn("drowned", "monster", "river", 12, 1, 2, true, {}, -64, 63);
        return pack;
    }

    std::shared_ptr<const Pack> Pack::Load(const std::string& folder, std::string& error) {
        auto pack = std::make_shared<Pack>();
        pack->folder = folder;
        std::error_code ec;
        const fs::path biomes = fs::path(folder) / "biomes";
        if (!fs::is_directory(biomes, ec)) {
            error = "the vanilla behavior pack at " + folder + " has no biomes folder";
            return nullptr;
        }
        for (const auto& entry : fs::directory_iterator(biomes, ec)) {
            const std::string name = entry.path().filename().string();
            const std::string suffix = ".biome.json";
            if (name.size() <= suffix.size() ||
                name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
                continue;
            json::Value doc;
            if (!ReadJson(entry.path(), doc))
                continue;
            pack->biomes[name.substr(0, name.size() - suffix.size())] = std::move(doc);
        }
        if (pack->biomes.empty()) {
            error = "the vanilla behavior pack at " + folder + " has no biome documents";
            return nullptr;
        }
        LoadFolder(fs::path(folder) / "features", pack->features);
        LoadFolder(fs::path(folder) / "feature_rules", pack->featureRules);
        LoadFolder(fs::path(folder) / "spawn_rules", pack->spawnRules);
        return pack;
    }

    const json::Value* Pack::BiomeComponents(const std::string& name) const {
        const auto it = biomes.find(name);
        if (it == biomes.end())
            return nullptr;
        const json::Value& c = it->second["minecraft:biome"]["components"];
        return c.IsObject() ? &c : nullptr;
    }
}
