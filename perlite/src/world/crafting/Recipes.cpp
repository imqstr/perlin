#include "world/crafting/Recipes.hpp"
#include "world/inventory/Inventory.hpp"
#include "util/Log.hpp"
#include "util/Json.hpp"
#include <fstream>
#include <filesystem>

#include "world/level/block/BlockCatalog.hpp"

#include "protocol/Packets.hpp"

#include <algorithm>
#include <random>
#include <sstream>
#include <unordered_set>
#include <limits>
#include <charconv>
#include <map>
#include <cctype>
#include <tuple>

namespace perlin::server {
    extern const char* const kRecipeText[];
    void SetPackBrews(std::vector<std::tuple<int, std::string, int>> brews);

    namespace {
        std::string_view Short(std::string_view n) {
            return n.starts_with("minecraft:") ? n.substr(10) : n;
        }
        std::string Bare(const std::string& n) {
            return std::string(Short(n));
        }
        bool Ends(std::string_view s, std::string_view t) {
            return s.ends_with(t);
        }
        std::vector<std::string> Split(const std::string& s, char c) {
            std::vector<std::string> out;
            if (s.empty())
                return out;
            size_t start = 0;
            for (size_t end; (end = s.find(c, start)) != std::string::npos; start = end + 1)
                out.emplace_back(s, start, end - start);
            out.emplace_back(s, start);
            return out;
        }
        // The behavior pack still uses legacy identifiers/aux values in some recipes. Map only
        // known transitions, preserving metadata for genuinely variant-based items (maps, banners).
        std::string RecipeName(std::string name, int& metadata) {
            name = Bare(name);
            if (const auto colon = name.rfind(':'); colon != std::string::npos) {
                int data = 0;
                const auto* first = name.data() + colon + 1;
                const auto* last = name.data() + name.size();
                const auto result = std::from_chars(first, last, data);
                if (result.ec == std::errc() && result.ptr == last) {
                    name.resize(colon);
                    metadata = data;
                }
            }
            static const std::map<std::string, std::string> aliases = {
                {"chain", "iron_chain"},
                {"emptymap", "empty_map"},
                {"chorus_fruit_popped", "popped_chorus_fruit"},
                {"speckled_melon", "glistering_melon_slice"},
                {"melon", "melon_slice"},
                {"reeds", "sugar_cane"},
                {"carrotonastick", "carrot_on_a_stick"},
                {"netherstar", "nether_star"},
                {"horsearmoriron", "iron_horse_armor"},
                {"horsearmorleather", "leather_horse_armor"},
                {"horsearmorgold", "golden_horse_armor"},
                {"appleenchanted", "enchanted_golden_apple"},
                {"fish", "cod"},
                {"cooked_fish", "cooked_cod"},
                {"sealantern", "sea_lantern"},
                {"turtle_shell_piece", "turtle_scute"},
                {"darkoak_sign", "dark_oak_sign"},
                {"muttonRaw", "mutton"},
                {"muttonCooked", "cooked_mutton"},
                {"record_5", "music_disc_5"},
                {"sign", "oak_sign"},
                {"cobweb", "web"},
                {"slime_block", "slime"},
            };
            if (name == "coal" && metadata == 1) {
                metadata = 0;
                return "charcoal";
            }
            if (name == "dye" && metadata >= 0 && metadata < 20) {
                static const char* const dyes[] = {
                    "ink_sac",    "red_dye",    "green_dye",      "cocoa_beans", "lapis_lazuli",
                    "purple_dye", "cyan_dye",   "light_gray_dye", "gray_dye",    "pink_dye",
                    "lime_dye",   "yellow_dye", "light_blue_dye", "magenta_dye", "orange_dye",
                    "bone_meal",  "black_dye",  "brown_dye",      "blue_dye",    "white_dye"};
                const std::string modern = dyes[metadata];
                metadata = 0;
                return modern;
            }
            if (name == "bucket" && metadata == 1) {
                metadata = 0;
                return "milk_bucket";
            }
            if ((name == "boat" || name == "chest_boat") && metadata >= 0 && metadata <= 7) {
                static const char* const woods[] = {"oak",    "spruce",   "birch",    "jungle",
                                                    "acacia", "dark_oak", "mangrove", "bamboo"};
                std::string modern = metadata == 7 ? (name == "boat" ? "bamboo_raft" : "bamboo_chest_raft")
                                                   : std::string(woods[metadata]) + "_" + name;
                metadata = 0;
                return modern;
            }
            if (name == "carpet" && metadata >= 0 && metadata < 16) {
                static const char* const colors[] = {
                    "white",      "orange", "magenta", "light_blue", "yellow", "lime",  "pink", "gray",
                    "light_gray", "cyan",   "purple",  "blue",       "brown",  "green", "red",  "black"};
                std::string modern = std::string(colors[metadata]) + "_carpet";
                metadata = 0;
                return modern;
            }
            if (name == "skull" && metadata >= 0 && metadata < 7) {
                static const char* const skulls[] = {"skeleton_skull", "wither_skeleton_skull", "zombie_head",
                                                     "player_head",    "creeper_head",          "dragon_head",
                                                     "piglin_head"};
                std::string modern = skulls[metadata];
                metadata = 0;
                return modern;
            }
            if (name == "banner_pattern" && metadata >= 0 && metadata < 6) {
                static const char* const patterns[] = {
                    "creeper_banner_pattern",       "skull_banner_pattern",
                    "flower_banner_pattern",        "mojang_banner_pattern",
                    "field_masoned_banner_pattern", "bordure_indented_banner_pattern"};
                std::string modern = patterns[metadata];
                metadata = 0;
                return modern;
            }
            if (name == "quartz_block" && metadata == 2) {
                metadata = 0;
                return "quartz_pillar";
            }
            if (name == "purpur_block" && metadata == 2) {
                metadata = 0;
                return "purpur_pillar";
            }
            if (name == "sandstone" && metadata == 3) {
                metadata = 0;
                return "smooth_sandstone";
            }
            if (((name == "piston" || name == "sticky_piston") && metadata == 1) ||
                ((name == "dispenser" || name == "dropper") && metadata == 3) ||
                ((name == "mangrove_planks" || name == "bamboo_planks") && metadata == 4))
                metadata = 0;
            const auto it = aliases.find(name);
            return it == aliases.end() ? name : it->second;
        }
        int PotionMeta(std::string name) {
            constexpr std::string_view prefix = "minecraft:potion_type:";
            if (!name.starts_with(prefix))
                return -1;
            name.erase(0, prefix.size());
            std::ranges::transform(name, name.begin(), [](unsigned char c) {
                return static_cast<char>(std::tolower(c));
            });
            static const char* const names[] = {"water",
                                                "mundane",
                                                "long_mundane",
                                                "thick",
                                                "awkward",
                                                "nightvision",
                                                "long_nightvision",
                                                "invisibility",
                                                "long_invisibility",
                                                "leaping",
                                                "long_leaping",
                                                "strong_leaping",
                                                "fire_resistance",
                                                "long_fire_resistance",
                                                "swiftness",
                                                "long_swiftness",
                                                "strong_swiftness",
                                                "slowness",
                                                "long_slowness",
                                                "water_breathing",
                                                "long_water_breathing",
                                                "healing",
                                                "strong_healing",
                                                "harming",
                                                "strong_harming",
                                                "poison",
                                                "long_poison",
                                                "strong_poison",
                                                "regeneration",
                                                "long_regeneration",
                                                "strong_regeneration",
                                                "strength",
                                                "long_strength",
                                                "strong_strength",
                                                "weakness",
                                                "long_weakness",
                                                "wither",
                                                "turtle_master",
                                                "long_turtle_master",
                                                "strong_turtle_master",
                                                "slow_falling",
                                                "long_slow_falling",
                                                "strong_slowness",
                                                "wind_charged",
                                                "weaving",
                                                "oozing",
                                                "infested"};
            for (int i = 0; i < static_cast<int>(std::size(names)); ++i)
                if (name == names[i])
                    return i;
            return -1;
        }
        int16_t ItemId(const std::string& name) {
            const CatalogItem* item = BlockCatalog::Instance().ItemByName("minecraft:" + name);
            return item ? item->networkId : 0;
        }
        bool FitsData(int wanted, int metadata) {
            return wanted < 0 || wanted == 32767 || wanted == metadata;
        }
    }

    Recipes& Recipes::Instance() {
        static Recipes r;
        return r;
    }

    bool Recipes::Matches(std::string_view ingredient, std::string_view item) {
        const std::string_view n = Short(item);
        if (ingredient.empty())
            return n.empty();
        if (ingredient[0] != '#')
            return Short(ingredient) == n;
        const std::string_view t = ingredient.substr(1);
        if (t == "planks")
            return Ends(n, "_planks");
        if (t == "logs")
            return n.contains("_log") || Ends(n, "_wood") || Ends(n, "_stem") || Ends(n, "_hyphae");
        if (t == "logs_that_burn")
            return (n.contains("_log") || Ends(n, "_wood")) && !n.contains("crimson") &&
                   !n.contains("warped");
        if (t == "coals")
            return n == "coal" || n == "charcoal";
        if (t == "stone_crafting_materials" || t == "stone_tool_materials")
            return n == "cobblestone" || n == "blackstone" || n == "cobbled_deepslate";
        if (t == "soul_fire_base_blocks")
            return n == "soul_sand" || n == "soul_soil";
        if (t == "wool")
            return Ends(n, "_wool");
        if (t == "wooden_slabs")
            return Ends(n, "_slab") &&
                   (n.contains("oak") || n.contains("spruce") || n.contains("birch") ||
                    n.contains("jungle") || n.contains("acacia") || n.contains("cherry") ||
                    n.contains("mangrove") || n.contains("bamboo") || n.contains("crimson") ||
                    n.contains("warped") || n.contains("pale_oak")) &&
                   !n.contains("mosaic");
        if (t == "mushrooms_for_stew")
            return n == "brown_mushroom" || n == "red_mushroom";
        if (t == "metal_nuggets")
            return n == "iron_nugget" || n == "gold_nugget";
        if (t == "egg")
            return n == "egg" || n == "blue_egg" || n == "brown_egg";
        if (t == "is_pickaxe")
            return Ends(n, "_pickaxe");
        if (t == "trim_templates")
            return Ends(n, "_armor_trim_smithing_template");
        if (t == "trim_materials") {
            std::string pattern, material;
            return TrimOf("minecraft:coast_armor_trim_smithing_template", std::string(n), pattern, material);
        }
        if (t == "trimmable_armors") {
            const auto* i = BlockCatalog::Instance().ItemByName("minecraft:" + std::string(n));
            return i && ArmorPoints(i->networkId) > 0;
        }
        return false;
    }

    bool Recipes::Matches(const RecipeIngredient& ingredient, std::string_view item, int metadata) {
        return FitsData(ingredient.metadata, metadata) && Matches(ingredient.item, item);
    }

    int Recipes::FuelTicks(std::string_view item) {
        const std::string_view n = Short(item);
        if (n.contains("crimson") || n.contains("warped"))
            return 0;
        if (n == "lava_bucket")
            return 20000;
        if (n == "coal_block")
            return 16000;
        if (n == "dried_kelp_block")
            return 4000;
        if (n == "blaze_rod")
            return 2400;
        if (n == "coal" || n == "charcoal")
            return 1600;
        if (Ends(n, "_boat") || Ends(n, "_raft"))
            return 1200;
        if (Ends(n, "_planks") || n.contains("_log") || Ends(n, "_wood") || Ends(n, "_fence") ||
            Ends(n, "_fence_gate") || n == "crafting_table" || n == "chest" || n == "trapped_chest" ||
            n == "bookshelf" || n == "barrel" || n == "jukebox" || n == "noteblock" || n == "lectern" ||
            n == "composter" || (Ends(n, "_stairs") && n.contains("oak")) || n == "bamboo_block" ||
            n == "cartography_table" || n == "fletching_table" || n == "smithing_table" || n == "loom" ||
            n == "daylight_detector")
            return 300;
        if (Ends(n, "_slab") &&
            (n.contains("oak") || n.contains("spruce") || n.contains("birch") || n.contains("jungle") ||
             n.contains("acacia") || n.contains("cherry") || n.contains("mangrove")))
            return 150;
        if ((Ends(n, "_sword") && n.contains("wooden")) || (Ends(n, "_pickaxe") && n.contains("wooden")) ||
            (Ends(n, "_axe") && n.contains("wooden")) || (Ends(n, "_shovel") && n.contains("wooden")) ||
            (Ends(n, "_hoe") && n.contains("wooden")) || n == "bow" || n == "fishing_rod" || n == "ladder" ||
            (Ends(n, "_door") && !n.contains("iron")) || (Ends(n, "_trapdoor") && !n.contains("iron")) ||
            Ends(n, "_sign"))
            return 200;
        if (n == "stick" || Ends(n, "_sapling") || Ends(n, "_wool") || n == "bowl" || Ends(n, "_button") ||
            n == "dead_bush" || n == "azalea" || n == "mangrove_propagule")
            return 100;
        if (Ends(n, "_carpet"))
            return 67;
        if (n == "bamboo" || n == "scaffolding")
            return 50;
        return 0;
    }

    void Recipes::Load() {
        if (loaded)
            return;
        loaded = true;
        std::string text;
        for (int i = 0; kRecipeText[i]; i++)
            text += kRecipeText[i];
        std::istringstream lines(text);
        std::string line;
        while (std::getline(lines, line)) {
            const std::vector<std::string> f = Split(line, '|');
            if (f.empty())
                continue;
            const auto parseOut = [&](const std::string& o, std::string& name, int& count, int& data) {
                const std::vector<std::string> p = Split(o, ':');
                name = !p.empty() ? p[0] : "";
                count = p.size() > 1 ? std::max(1, std::atoi(p[1].c_str())) : 1;
                data = p.size() > 2 ? std::atoi(p[2].c_str()) : 0;
            };
            if ((f[0] == "S" && f.size() == 7) || (f[0] == "L" && f.size() == 5)) {
                CraftRecipe r;
                r.identifier = "minecraft:" + f[1];
                r.shaped = f[0] == "S";
                bool ok = true;
                if (r.shaped) {
                    r.width = std::atoi(f[3].c_str());
                    r.height = std::atoi(f[4].c_str());
                    for (const std::string& c : Split(f[5], ',')) {
                        if (!c.empty() && c[0] != '#' && !ItemId(c))
                            ok = false;
                        r.input.push_back({c, 1});
                    }
                    parseOut(f[6], r.output, r.outputCount, r.outputData);
                } else {
                    for (const std::string& c : Split(f[3], ',')) {
                        const size_t star = c.find('*');
                        RecipeIngredient in{c.substr(0, star),
                                            star == std::string::npos ? 1 : std::atoi(c.c_str() + star + 1)};
                        if (!in.item.empty() && in.item[0] != '#' && !ItemId(in.item))
                            ok = false;
                        for (int k = 0; k < std::max(1, in.count); k++)
                            r.input.push_back({in.item, 1});
                    }
                    parseOut(f[4], r.output, r.outputCount, r.outputData);
                }
                r.block = f[2];
                r.outputId = ItemId(r.output);
                if (!ok || !r.outputId || r.input.size() > 9)
                    continue;
                r.netId = static_cast<uint32_t>(crafting.size() + 1);
                crafting.push_back(std::move(r));
            } else if (f[0] == "F" && f.size() == 4) {
                SmeltRecipe s;
                for (const std::string& t : Split(f[1], ',')) {
                    s.furnace |= t == "furnace";
                    s.blast |= t == "blast_furnace";
                    s.smoker |= t == "smoker";
                    s.campfire |= t == "campfire" || t == "soul_campfire";
                }
                s.input = f[2];
                int data = 0;
                parseOut(f[3], s.output, s.outputCount, data);
                s.outputData = data;
                s.outputId = ItemId(s.output);
                if (s.outputId)
                    smelting.push_back(std::move(s));
            }
        }
        // Native stonecutter rules. Build only recipes with known protocol item IDs.
        const auto cut = [&](std::string from, std::string to, int count = 1) {
            if (!ItemId(from) || !ItemId(to))
                return;
            CraftRecipe r;
            r.identifier = "perlite:stonecut_" + from + "_" + to;
            r.block = "stonecutter";
            r.input = {{from, 1}};
            r.output = to;
            r.outputId = ItemId(to);
            r.outputCount = count;
            crafting.push_back(std::move(r));
        };
        for (const auto* material : {"stone",
                                     "cobblestone",
                                     "mossy_cobblestone",
                                     "granite",
                                     "diorite",
                                     "andesite",
                                     "sandstone",
                                     "red_sandstone",
                                     "quartz",
                                     "purpur",
                                     "brick",
                                     "stone_brick",
                                     "mossy_stone_brick",
                                     "nether_brick",
                                     "red_nether_brick",
                                     "prismarine",
                                     "dark_prismarine",
                                     "end_stone_brick",
                                     "blackstone",
                                     "polished_blackstone",
                                     "cobbled_deepslate",
                                     "polished_deepslate",
                                     "deepslate_brick",
                                     "deepslate_tile",
                                     "mud_brick",
                                     "tuff",
                                     "polished_tuff",
                                     "tuff_brick"}) {
            std::string base(material);
            std::string input = base;
            if (base == "brick" || base.ends_with("_brick") || base == "deepslate_tile")
                input += "s";
            if (base == "quartz" || base == "purpur")
                input += "_block";
            cut(input, base + "_slab", 2);
            cut(input, base + "_stairs");
            cut(input, base + "_wall");
        }
        for (const auto* material : {"granite", "diorite", "andesite", "blackstone", "tuff"}) {
            std::string base(material), polished = "polished_" + base;
            cut(base, polished);
            cut(base, polished + "_slab", 2);
            cut(base, polished + "_stairs");
            cut(base, polished + "_wall");
        }
        cut("stone", "stone_bricks");
        cut("cobbled_deepslate", "polished_deepslate");
        cut("cobbled_deepslate", "deepslate_bricks");
        cut("cobbled_deepslate", "deepslate_tiles");
        // The smithing recipes are available even when the vanilla behavior pack has not been imported.
        if (std::ranges::none_of(crafting, [](const CraftRecipe& r) {
                return r.smithing && !r.trim;
            })) {
            for (const char* suffix : {"sword", "pickaxe", "axe", "shovel", "hoe", "helmet", "chestplate",
                                       "leggings", "boots", "spear", "horse_armor", "nautilus_armor"}) {
                CraftRecipe r;
                r.block = "smithing_table";
                r.smithing = true;
                r.output = std::string("netherite_") + suffix;
                r.identifier = "minecraft:smithing_" + r.output;
                r.input = {{"netherite_upgrade_smithing_template", 1},
                           {std::string("diamond_") + suffix, 1},
                           {"netherite_ingot", 1}};
                r.outputId = ItemId(r.output);
                if (r.outputId && ItemId(r.input[1].item))
                    crafting.push_back(std::move(r));
            }
        }
        if (std::ranges::none_of(crafting, [](const CraftRecipe& r) {
                return r.trim;
            })) {
            CraftRecipe r;
            r.block = "smithing_table";
            r.smithing = r.trim = true;
            r.identifier = "minecraft:smithing_armor_trim";
            r.output = "trim";
            r.input = {{"#trim_templates", 1}, {"#trimmable_armors", 1}, {"#trim_materials", 1}};
            crafting.push_back(std::move(r));
        }
        AddBoxDyeing();
        // Network recipe ids are session-local and must match the advertised catalog.
        for (size_t i = 0; i < crafting.size(); ++i)
            crafting[i].netId = static_cast<uint32_t>(i + 1);
        nextRecipeId = static_cast<uint32_t>(crafting.size() + 1);
        RebuildBody();
    }

    // A shulker box and a dye give the box of that colour. The game lists every pair of boxes.
    void Recipes::AddBoxDyeing() {
        static constexpr const char* kColours[] = {
            "white",      "orange", "magenta", "light_blue", "yellow", "lime",  "pink", "gray",
            "light_gray", "cyan",   "purple",  "blue",       "brown",  "green", "red",  "black"};
        std::vector<std::string> boxes{"undyed_shulker_box"};
        for (const char* colour : kColours)
            boxes.push_back(std::string(colour) + "_shulker_box");
        for (size_t to = 1; to < boxes.size(); to++)
            for (const std::string& from : boxes) {
                CraftRecipe r;
                r.identifier = "minecraft:" + boxes[to] + "_from_" + from;
                r.dyesBox = true;
                r.input = {{from, 1}, {std::string(kColours[to - 1]) + "_dye", 1}};
                r.output = boxes[to];
                r.outputId = ItemId(r.output);
                if (from != boxes[to] && r.outputId && ItemId(from) && ItemId(r.input[1].item))
                    crafting.push_back(std::move(r));
            }
    }

    void Recipes::RebuildBody() {
        proto::CraftingDataPacket p;
        std::mt19937_64 rng(42);
        const auto ingredient = [](const RecipeIngredient& in) {
            proto::RecipeIngredient r;
            if (in.item.empty()) {
                r.type = proto::RecipeIngredientType::Invalid;
                return r;
            }
            r.type = proto::RecipeIngredientType::Valid;
            r.count = in.count;
            r.metadata = in.metadata < 0 ? 32767 : in.metadata;
            if (in.item[0] == '#') {
                r.descriptorType = "item_tag";
                r.tag = "minecraft:" + in.item.substr(1);
            } else {
                r.descriptorType = "name";
                r.name = "minecraft:" + in.item;
            }
            return r;
        };
        for (const CraftRecipe& r : crafting) {
            if (r.trim) {
                proto::SmithingTrimRecipe t;
                t.recipeId = r.identifier;
                t.template_ = ingredient(r.input[0]);
                t.addition = ingredient(r.input[2]);
                t.input = ingredient(r.input[1]);
                t.block = "smithing_table";
                t.networkId = r.netId;
                p.smithingTrimRecipes.push_back(std::move(t));
                continue;
            }
            if (r.smithing) {
                proto::SmithingTransformRecipe t;
                t.recipeId = r.identifier;
                t.template_ = ingredient(r.input[0]);
                t.base = ingredient(r.input[1]);
                t.addition = ingredient(r.input[2]);
                t.result.networkId = r.outputId;
                t.result.count = 1;
                t.tag = "smithing_table";
                t.networkId = r.netId;
                p.smithingTransformRecipes.push_back(std::move(t));
                continue;
            }
            proto::ItemLegacy out;
            out.networkId = r.outputId;
            out.count = static_cast<uint16_t>(r.outputCount);
            out.metadata = static_cast<uint32_t>(r.outputData);
            if (const CatalogItem* item = BlockCatalog::Instance().ItemById(r.outputId); item && item->block)
                out.blockRuntimeId = item->blockHash;
            net::Uuid uuid;
            for (auto& b : uuid.bytes)
                b = static_cast<uint8_t>(rng());
            if (r.shaped) {
                proto::ShapedRecipe s;
                s.recipeId = r.identifier;
                s.priority = r.priority;
                s.width = r.width;
                s.height = r.height;
                for (const auto& in : r.input)
                    s.input.push_back(ingredient(in));
                s.output.push_back(out);
                s.uuid = uuid;
                s.block = r.block;
                s.networkId = r.netId;
                p.shapedRecipes.push_back(std::move(s));
            } else {
                proto::ShapelessRecipe s;
                s.recipeId = r.identifier;
                s.priority = r.priority;
                for (const auto& in : r.input)
                    s.input.push_back(ingredient(in));
                s.output.push_back(out);
                s.uuid = uuid;
                s.block = r.block;
                s.networkId = r.netId;
                (r.dyesBox ? p.shulkerBoxRecipes : p.shapelessRecipes).push_back(std::move(s));
            }
        }
        // Brewing, so the client lets ingredients and potions into the stand.
        ForEachBrew([&](int from, const std::string& ingredient, int to) {
            proto::PotionTypeRecipesEntry e;
            e.inputItemId = ItemId("potion");
            e.inputItemMeta = from;
            e.ingredientId = ItemId(ingredient);
            e.outputItemId = ItemId("potion");
            e.outputItemMeta = to;
            if (e.inputItemId && e.ingredientId)
                p.potionTypeRecipes.push_back(e);
        });
        if (ItemId("potion") && ItemId("gunpowder") && ItemId("splash_potion"))
            p.potionContainerRecipes.push_back(
                {ItemId("potion"), ItemId("gunpowder"), ItemId("splash_potion")});
        if (ItemId("splash_potion") && ItemId("dragon_breath") && ItemId("lingering_potion"))
            p.potionContainerRecipes.push_back(
                {ItemId("splash_potion"), ItemId("dragon_breath"), ItemId("lingering_potion")});
        p.clearRecipes = true;
        // A shield carries one more field, and the recipes load before any player binds its id.
        const net::context::ScopedSettings codec({net::context::Protocol(), ItemId("shield")});
        net::EncodeChecked(p, body);
    }

    // Use the supplied version's recipe catalog, including ingredient metadata and container returns.
    // The compiled fallback is retained only if a usable crafting pack was not found.
    void Recipes::LoadPackRecipes() {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path dir = fs::path(packDir) / "recipes";
        if (packDir.empty() || !fs::is_directory(dir, ec))
            return;
        const auto itemOf = [](json::View v) {
            if (v.isString())
                return Bare(v.str());
            if (const std::string tag = v["tag"].str(); !tag.empty())
                return "#" + Bare(tag);
            return Bare(v["item"].str());
        };
        const auto ingredientOf = [&](json::View v) -> RecipeIngredient {
            int data = static_cast<int>(v["data"].int64(-1));
            auto name = RecipeName(itemOf(v), data);
            return {std::move(name), static_cast<int>(v["count"].int64(1)), data};
        };
        const auto validIngredient = [](const RecipeIngredient& in) {
            if (in.count < 1 || in.count > 64 || in.item.empty())
                return false;
            if (in.item[0] != '#')
                return ItemId(in.item) != 0;
            for (const auto& item : BlockCatalog::Instance().Items())
                if (Recipes::Matches(in.item, item.name))
                    return true;
            return false;
        };
        const auto outputOf = [&](json::View v) -> RecipeOutput {
            int data = static_cast<int>(v["data"].int64(0));
            const auto name = RecipeName(itemOf(v), data);
            return {ItemId(name), static_cast<int>(v["count"].int64(1)), data};
        };
        std::vector<fs::path> files;
        for (const auto& e : fs::recursive_directory_iterator(dir, ec))
            if (e.is_regular_file() && e.path().extension() == ".json")
                files.push_back(e.path());
        std::ranges::sort(files);
        std::vector<CraftRecipe> packCraft;
        std::vector<SmeltRecipe> packSmelt;
        std::vector<std::tuple<int, std::string, int>> brews;
        size_t brewContainers = 0;
        std::unordered_set<std::string> identifiers;
        size_t normal = 0, station = 0, rejected = 0, unsupported = 0;
        for (const fs::path& file : files) {
            std::ifstream in(file);
            std::stringstream text;
            text << in.rdbuf();
            std::string contents = text.str();
            if (contents.starts_with("\xef\xbb\xbf"))
                contents.erase(0, 3);
            const auto document = json::Document::Parse(contents);
            const json::View doc = json::Root(document);
            if (!document) {
                ++rejected;
                continue;
            }
            for (const auto& [kind, def] : doc.members()) {
                if (!kind.starts_with("minecraft:recipe_"))
                    continue;
                const auto has = [&](const char* t) {
                    return std::ranges::any_of(def["tags"].items(), [&](json::View v) {
                        return v.str() == t;
                    });
                };
                if (has("deprecated")) {
                    ++unsupported;
                    continue;
                }
                if (kind == "minecraft:recipe_brewing_mix") {
                    const int from = PotionMeta(def["input"].str()), to = PotionMeta(def["output"].str());
                    int meta = 0;
                    auto reagent = RecipeName(def["reagent"].str(), meta);
                    if (from < 0 || to < 0 || !ItemId(reagent) || meta != 0) {
                        ++rejected;
                        continue;
                    }
                    brews.emplace_back(from, std::move(reagent), to);
                    continue;
                }
                if (kind == "minecraft:recipe_brewing_container") {
                    const auto in = def["input"].str(), out = def["output"].str(),
                               reagent = def["reagent"].str();
                    if ((in == "minecraft:potion" && reagent == "minecraft:gunpowder" &&
                         out == "minecraft:splash_potion") ||
                        (in == "minecraft:splash_potion" && reagent == "minecraft:dragon_breath" &&
                         out == "minecraft:lingering_potion"))
                        ++brewContainers;
                    else
                        ++unsupported;
                    continue;
                }
                if (kind == "minecraft:recipe_furnace") {
                    const auto i = ingredientOf(def["input"]);
                    const auto o = outputOf(def["output"]);
                    if (!validIngredient(i) || !o.itemId || o.count <= 0 || o.count > MaxStack(o.itemId)) {
                        ++rejected;
                        continue;
                    }
                    SmeltRecipe s;
                    s.input = i.item;
                    s.inputData = i.metadata;
                    s.output = BlockCatalog::Instance().ItemById(o.itemId)->name;
                    s.outputId = o.itemId;
                    s.outputCount = o.count;
                    s.outputData = o.metadata;
                    s.furnace = has("furnace");
                    s.blast = has("blast_furnace");
                    s.smoker = has("smoker");
                    s.campfire = has("campfire") || has("soul_campfire");
                    if (s.furnace || s.blast || s.smoker || s.campfire)
                        packSmelt.push_back(std::move(s));
                    continue;
                }
                CraftRecipe r;
                r.identifier = def["description"]["identifier"].str("minecraft:" + file.stem().string());
                r.priority = static_cast<int>(def["priority"].int64(0));
                if (kind == "minecraft:recipe_smithing_transform" ||
                    kind == "minecraft:recipe_smithing_trim") {
                    r.smithing = true;
                    r.trim = kind == "minecraft:recipe_smithing_trim";
                    r.block = "smithing_table";
                    r.input = {ingredientOf(def["template"]), ingredientOf(def["base"]),
                               ingredientOf(def["addition"])};
                    const auto out = outputOf(def["result"]);
                    r.output =
                        r.trim
                            ? "trim"
                            : (out.itemId ? Bare(BlockCatalog::Instance().ItemById(out.itemId)->name) : "");
                    r.outputId = r.trim ? 0 : out.itemId;
                } else if (kind == "minecraft:recipe_shaped" || kind == "minecraft:recipe_shapeless") {
                    if (has("deprecated")) {
                        ++unsupported;
                        continue;
                    }
                    if (has("crafting_table"))
                        r.block = "crafting_table";
                    else if (has("stonecutter"))
                        r.block = "stonecutter";
                    else if (has("cartography_table"))
                        r.block = "cartography_table";
                    else {
                        ++unsupported;
                        continue;
                    }
                    r.shaped = kind == "minecraft:recipe_shaped";
                    if (r.shaped) {
                        std::vector<std::string> rows;
                        for (const auto& row : def["pattern"].items())
                            rows.push_back(row.str());
                        // Bedrock's authored patterns may omit trailing spaces (notably stairs: #, ##, ###).
                        // Pad to the widest row before encoding the rectangular network recipe.
                        size_t width = 0;
                        for (const auto& row : rows)
                            width = std::max(width, row.size());
                        if (rows.empty() || rows.size() > 3 || width == 0 || width > 3) {
                            ++rejected;
                            continue;
                        }
                        for (auto& row : rows)
                            row.resize(width, ' ');
                        r.width = static_cast<int>(width);
                        r.height = static_cast<int>(rows.size());
                        bool missing = false;
                        for (const auto& row : rows)
                            for (const char ch : row) {
                                if (ch == ' ')
                                    r.input.push_back({});
                                else {
                                    auto i = ingredientOf(def["key"][std::string(1, ch)]);
                                    if (i.item.empty())
                                        missing = true;
                                    r.input.push_back(std::move(i));
                                }
                            }
                        if (missing) {
                            ++rejected;
                            continue;
                        }
                    } else {
                        for (const auto& i : def["ingredients"].items())
                            r.input.push_back(ingredientOf(i));
                    }
                    const auto& result = def["result"];
                    const auto& primary = result.isArray() ? result[0] : result;
                    const auto o = outputOf(primary);
                    r.output = o.itemId ? Bare(BlockCatalog::Instance().ItemById(o.itemId)->name) : "";
                    r.outputId = o.itemId;
                    r.outputCount = o.count;
                    r.outputData = o.metadata;
                    if (result.isArray())
                        for (size_t i = 1; i < result.size(); ++i)
                            r.byproducts.push_back(outputOf(result[i]));
                } else {
                    ++unsupported;
                    continue;
                }
                if (r.input.empty() || r.input.size() > 9 ||
                    std::ranges::none_of(r.input,
                                         [](const auto& i) {
                                             return !i.item.empty();
                                         }) ||
                    std::ranges::any_of(r.input,
                                        [&](const auto& i) {
                                            return !(r.shaped && i.item.empty()) && !validIngredient(i);
                                        }) ||
                    (!r.trim && (!r.outputId || r.outputCount <= 0 || r.outputCount > MaxStack(r.outputId) ||
                                 r.outputData < 0 || r.outputData > 65535)) ||
                    std::ranges::any_of(r.byproducts, [](const auto& o) {
                        return !o.itemId || o.count <= 0 || o.count > MaxStack(o.itemId) || o.metadata < 0 ||
                               o.metadata > 65535;
                    })) {
                    ++rejected;
                    continue;
                }
                if (!identifiers.insert(r.identifier).second)
                    continue;
                if (r.block == "crafting_table")
                    ++normal;
                else
                    ++station;
                packCraft.push_back(std::move(r));
            }
        }
        // A complete vanilla pack replaces the compiled snapshot. For a partial pack, retain
        // unrelated defaults and replace only recipes explicitly supplied by the pack.
        if (normal >= 1000)
            crafting = std::move(packCraft);
        else {
            std::erase_if(crafting, [&](const CraftRecipe& r) {
                return identifiers.contains(r.identifier);
            });
            crafting.insert(crafting.end(), std::make_move_iterator(packCraft.begin()),
                            std::make_move_iterator(packCraft.end()));
        }
        if (packSmelt.size() >= 50)
            smelting = std::move(packSmelt);
        else
            smelting.insert(smelting.begin(), std::make_move_iterator(packSmelt.begin()),
                            std::make_move_iterator(packSmelt.end()));
        const auto brewCount = brews.size();
        SetPackBrews(std::move(brews));
        Log("perlite",
            "Vanilla behavior pack: {} crafting, {} station, {} cooking recipes; {} rejected, {} brewing mixes, {} brewing container recipes, {} unsupported/deprecated definitions",
            normal, station, smelting.size(), rejected, brewCount, brewContainers, unsupported);
    }

    uint32_t Recipes::RegisterPluginRecipe(const void* owner, CraftRecipe recipe) {
        if (!loaded || !owner || (pluginOwner && pluginOwner != owner) || nextRecipeId == 0 ||
            pluginRecipeIds.size() >= 256 || std::ranges::any_of(crafting, [&](const auto& r) {
                return r.identifier == recipe.identifier;
            }))
            return 0;
        pluginOwner = owner;
        recipe.netId = nextRecipeId++;
        auto id = recipe.netId;
        pluginRecipeIds.insert(recipe.identifier);
        crafting.push_back(std::move(recipe));
        RebuildBody();
        return id;
    }
    bool Recipes::RemovePluginRecipe(const void* owner, const std::string& identifier) {
        if (pluginOwner != owner || !pluginRecipeIds.erase(identifier))
            return false;
        std::erase_if(crafting, [&](const auto& r) {
            return r.identifier == identifier;
        });
        RebuildBody();
        if (pluginRecipeIds.empty())
            pluginOwner = nullptr;
        return true;
    }
    void Recipes::ClearPluginRecipes(const void* owner) {
        if (pluginOwner != owner)
            return;
        std::erase_if(crafting, [&](const auto& r) {
            return pluginRecipeIds.contains(r.identifier);
        });
        pluginRecipeIds.clear();
        pluginOwner = nullptr;
        RebuildBody();
    }

    const CraftRecipe* Recipes::ByNetId(uint32_t id) const {
        if (id == 0)
            return nullptr;
        const auto it =
            std::lower_bound(crafting.begin(), crafting.end(), id, [](const CraftRecipe& r, uint32_t n) {
                return r.netId < n;
            });
        return it != crafting.end() && it->netId == id ? &*it : nullptr;
    }

    const SmeltRecipe* Recipes::Smelt(std::string_view item, int station, int metadata) const {
        const std::string_view n = Short(item);
        for (const SmeltRecipe& s : smelting) {
            const bool here = (station == 0 && s.furnace) || (station == 1 && s.blast) ||
                              (station == 2 && s.smoker) || (station == 3 && s.campfire);
            if (here && FitsData(s.inputData, metadata) && Matches(s.input, n))
                return &s;
        }
        return nullptr;
    }
}
