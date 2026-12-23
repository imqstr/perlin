#include "world/loot/BedrockLoot.hpp"
#include "world/inventory/LootEnchant.hpp"
#include "util/Json.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/loot/Loot.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace perlin::server::bedrockloot {
    namespace {
        using V = json::View;
        namespace fs = std::filesystem;
        std::map<std::string, json::Document> tables;
        std::set<std::string> supported, overrides;
        std::string Bare(std::string s) {
            if (s.starts_with("minecraft:"))
                s.erase(0, 10);
            return s;
        }
        std::string Key(std::string s) {
            s = Bare(std::move(s));
            if (s.starts_with("loot_tables/"))
                s.erase(0, 12);
            if (s.ends_with(".json"))
                s.resize(s.size() - 5);
            return s;
        }
        bool Number(const V& v) {
            return v.isNumber() && std::isfinite(v.number());
        }
        bool Range(const V& v) {
            return Number(v) ||
                   (v.isObject() && Number(v["min"]) && Number(v["max"]) &&
                    v["min"].number() <= v["max"].number()) ||
                   (v.isArray() && v.size() == 2 && Number(v[0]) && Number(v[1]) &&
                    v[0].number() <= v[1].number());
        }
        std::pair<double, double> Bounds(const V& v) {
            if (Number(v))
                return {v.number(), v.number()};
            if (v.isArray())
                return {v[0].number(), v[1].number()};
            return {v["min"].number(), v["max"].number()};
        }
        bool Limited(const V& v, double low, double high) {
            if (!Range(v))
                return false;
            const auto [a, b] = Bounds(v);
            return a >= low && b <= high;
        }
        constexpr const char* colors[] = {"white", "orange", "magenta",    "light_blue", "yellow", "lime",
                                          "pink",  "gray",   "light_gray", "cyan",       "purple", "blue",
                                          "brown", "green",  "red",        "black"};
        std::string ItemName(std::string n, int& meta) {
            n = Bare(std::move(n));
            const auto color = [&](const char* suffix) {
                if (meta < 0 || meta >= 16)
                    return std::string();
                std::string s = std::string(colors[meta]) + suffix;
                meta = 0;
                return s;
            };
            if (n == "wool")
                n = color("_wool");
            else if (n == "carpet")
                n = color("_carpet");
            else if (n == "fish") {
                static constexpr const char* fish[] = {"cod", "salmon", "tropical_fish", "pufferfish"};
                if (meta >= 0 && meta < 4) {
                    n = fish[meta];
                    meta = 0;
                } else
                    return {};
            } else if (n == "dye") {
                static constexpr const char* dyes[] = {
                    "ink_sac",    "red_dye",    "green_dye",      "cocoa_beans", "lapis_lazuli",
                    "purple_dye", "cyan_dye",   "light_gray_dye", "gray_dye",    "pink_dye",
                    "lime_dye",   "yellow_dye", "light_blue_dye", "magenta_dye", "orange_dye",
                    "bone_meal",  "black_dye",  "brown_dye",      "blue_dye",    "white_dye"};
                if (meta >= 0 && meta < 20) {
                    n = dyes[meta];
                    meta = 0;
                } else
                    return {};
            } else if (n == "skull") {
                static constexpr const char* skulls[] = {
                    "skeleton_skull", "wither_skeleton_skull", "zombie_head", "player_head",
                    "creeper_head",   "dragon_head",           "piglin_head"};
                if (meta >= 0 && meta < 7) {
                    n = skulls[meta];
                    meta = 0;
                } else
                    return {};
            } else if (n == "sapling") {
                static constexpr const char* saplings[] = {"oak_sapling",    "spruce_sapling",
                                                           "birch_sapling",  "jungle_sapling",
                                                           "acacia_sapling", "dark_oak_sapling"};
                if (meta >= 0 && meta < 6) {
                    n = saplings[meta];
                    meta = 0;
                } else
                    return {};
            } else if (n == "coal" && meta == 1) {
                n = "charcoal";
                meta = 0;
            } else if (n == "banner_pattern") {
                static constexpr const char* patterns[] = {
                    "creeper_banner_pattern",       "skull_banner_pattern",
                    "flower_banner_pattern",        "mojang_banner_pattern",
                    "field_masoned_banner_pattern", "bordure_indented_banner_pattern",
                    "piglin_banner_pattern"};
                if (meta >= 0 && meta < 7) {
                    n = patterns[meta];
                    meta = 0;
                } else
                    return {};
            } else if (n == "bucket" && meta == 1) {
                n = "milk_bucket";
                meta = 0;
            }
            static const std::map<std::string, std::string> alias = {
                {"muttonRaw", "mutton"},
                {"muttonCooked", "cooked_mutton"},
                {"appleEnchanted", "enchanted_golden_apple"},
                {"clownfish", "tropical_fish"},
                {"chain", "iron_chain"},
                {"fireball", "fire_charge"},
                {"netherstar", "nether_star"},
                {"netherStar", "nether_star"},
                {"map", "filled_map"},
                {"totem", "totem_of_undying"},
                {"horsearmordiamond", "diamond_horse_armor"},
                {"horsearmorgold", "golden_horse_armor"},
                {"horsearmoriron", "iron_horse_armor"},
                {"horsearmorleather", "leather_horse_armor"},
                {"record_13", "music_disc_13"},
                {"record_cat", "music_disc_cat"},
                {"record_otherside", "music_disc_otherside"},
                {"record_pigstep", "music_disc_pigstep"},
                {"speckled_melon", "glistering_melon_slice"},
                {"sign", "oak_sign"},
                {"waterlily", "lily_pad"},
                {"emptymap", "empty_map"},
                {"cooked_fish", "cooked_cod"}};
            const auto& catalog = BlockCatalog::Instance();
            // Current native identifiers win over legacy aliases (not Java block-name mappings).
            if (const auto* i = catalog.ItemByName("minecraft:" + n))
                return i->name;
            if (const auto it = alias.find(n); it != alias.end())
                n = it->second;
            if (const auto* i = catalog.ItemByName("minecraft:" + n))
                return i->name;
            return LootTables::BedrockItemName(n);
        }
        int Potion(std::string id) {
            id = Bare(std::move(id));
            static constexpr const char* names[] = {"water",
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
                if (id == names[i])
                    return i;
            return -1;
        }
        bool ConditionsValid(const V& a) {
            if (a.isNull())
                return true;
            if (!a.isArray())
                return false;
            for (const auto& c : a.items()) {
                const auto n = Bare(c["condition"].str());
                if (n == "killed_by_player" || n == "killed_by_player_or_pets" || n == "is_baby")
                    continue;
                if (n == "random_chance" && Limited(c["chance"], 0, 1))
                    continue;
                if (n == "random_chance_with_looting" && Limited(c["chance"], 0, 1) &&
                    Limited(c["looting_multiplier"], 0, 1))
                    continue;
                if (n == "random_difficulty_chance" && Limited(c["default_chance"], 0, 1)) {
                    bool ok = true;
                    for (auto k : {"peaceful", "easy", "normal", "hard"})
                        if (!c[k].isNull() && !Limited(c[k], 0, 1))
                            ok = false;
                    if (ok)
                        continue;
                }
                if (n == "entity_properties" && c["entity"].str() == "this" && c["properties"].size() == 1 &&
                    c["properties"]["on_fire"].isBool())
                    continue;
                if ((n == "entity_killed" || n == "killed_by_entity" || n == "passenger_of_entity") &&
                    c["entity_type"].isString())
                    continue;
                if ((n == "has_variant" || n == "has_mark_variant") && Number(c["value"]))
                    continue;
                return false;
            }
            return true;
        }
        bool FunctionsValid(const V& a) {
            if (a.isNull())
                return true;
            if (!a.isArray())
                return false;
            for (const auto& f : a.items()) {
                if (!ConditionsValid(f["conditions"]))
                    return false;
                const auto n = Bare(f["function"].str());
                if ((n == "set_count" || n == "looting_enchant") && Limited(f["count"], 0, 4096) &&
                    (f["limit"].isNull() || Limited(f["limit"], 0, 4096)))
                    continue;
                if (n == "set_data" && Limited(f["data"], 0, 65535))
                    continue;
                if (n == "set_damage" && Limited(f["damage"], 0, 1) &&
                    (f["add"].isNull() || (f["add"].isBool() && !f["add"].boolean())))
                    continue;
                if (n == "random_aux_value" && Limited(f["values"], 0, 65535))
                    continue;
                if (n == "set_data_from_color_index" || n == "furnace_smelt" || n == "explosion_decay")
                    continue;
                if (n == "set_potion" && Potion(f["id"].str()) >= 0)
                    continue;
                if (n == "set_ominous_bottle_amplifier" && Limited(f["amplifier"], 0, 4))
                    continue;
                if (n == "set_armor_trim" && f["material"].isString() && f["pattern"].isString())
                    continue;
                if (n == "specific_enchants" && f["enchants"].isArray()) {
                    bool ok = true;
                    for (const auto& e : f["enchants"].items())
                        if (EnchantId(e["id"].str()) < 0 || !Limited(e["level"], 1, 255))
                            ok = false;
                    if (ok)
                        continue;
                }
                if (n == "enchant_with_levels" && Limited(f["levels"], 0, 100) &&
                    (f["treasure"].isNull() || f["treasure"].isBool()))
                    continue;
                if (n == "enchant_randomly" && (f["treasure"].isNull() || f["treasure"].isBool()))
                    continue;
                // Deliberately do not approximate regional difficulty,
                // exploration maps, stew effects, or additive durability modifiers.
                return false;
            }
            return true;
        }
        bool TableValid(const std::string& key, std::set<std::string>& stack) {
            if (stack.size() >= 12 || stack.contains(key))
                return false;
            const auto it = tables.find(key);
            if (it == tables.end())
                return false;
            const V v = it->second.root();
            if (!v["pools"].isArray() || !FunctionsValid(v["functions"]))
                return false;
            stack.insert(key);
            const bool ok = [&] {
                for (const auto& p : v["pools"].items()) {
                    if (!p["tiers"].isNull() || !p["bonus_rolls"].isNull() || !Limited(p["rolls"], 0, 128) ||
                        !p["entries"].isArray() || !ConditionsValid(p["conditions"]) ||
                        !FunctionsValid(p["functions"]))
                        return false;
                    for (const auto& e : p["entries"].items()) {
                        if (!ConditionsValid(e["conditions"]) || !FunctionsValid(e["functions"]) ||
                            (!e["weight"].isNull() && !Limited(e["weight"], 0, 1000000)) ||
                            (!e["quality"].isNull() && !Limited(e["quality"], -1000, 1000)))
                            return false;
                        const auto type = Bare(e["type"].str());
                        if (type == "empty")
                            continue;
                        if (type == "item" && e["name"].isString()) {
                            // The 26.x spear-specific enchantment registry is not yet implemented.
                            if (e["name"].str().ends_with("_spear"))
                                for (const auto& f : e["functions"].items())
                                    if (Bare(f["function"].str()).starts_with("enchant_"))
                                        return false;
                            continue;
                        }
                        if (type == "loot_table" && TableValid(Key(e["name"].str()), stack))
                            continue;
                        return false;
                    }
                }
                return true;
            }();
            stack.erase(key);
            return ok;
        }
        struct Raw {
            std::string name;
            int count = 1, meta = 0;
            ItemStack item;
            bool smelt = false, invalid = false;
            std::optional<double> durability;
        };
        struct Roller {
            const Context& c;
            std::mt19937& rng;
            double unit() {
                return std::generate_canonical<double, 53>(rng);
            }
            int integer(const V& v) {
                auto [a, b] = Bounds(v);
                return std::uniform_int_distribution<int>(static_cast<int>(a), static_cast<int>(b))(rng);
            }
            double real(const V& v) {
                auto [a, b] = Bounds(v);
                return a == b ? a : a + (b - a) * unit();
            }
            bool conditions(const V& a) {
                for (const auto& v : a.items()) {
                    auto n = Bare(v["condition"].str());
                    bool pass = false;
                    if (n == "killed_by_player")
                        pass = c.killedByPlayer;
                    else if (n == "killed_by_player_or_pets")
                        pass = c.killedByPlayer || c.killedByPet;
                    else if (n == "is_baby")
                        pass = c.baby;
                    else if (n == "random_chance")
                        pass = unit() < real(v["chance"]);
                    else if (n == "random_chance_with_looting")
                        pass = unit() < real(v["chance"]) +
                                            std::clamp(c.looting, 0, 255) * real(v["looting_multiplier"]);
                    else if (n == "random_difficulty_chance") {
                        static constexpr const char* levels[] = {"peaceful", "easy", "normal", "hard"};
                        const auto& ch = v[levels[std::clamp(c.difficulty, 0, 3)]];
                        pass = unit() < real(ch.isNull() ? v["default_chance"] : ch);
                    } else if (n == "entity_properties")
                        pass = c.burning == v["properties"]["on_fire"].boolean();
                    else if (n == "entity_killed")
                        pass = Bare(c.entity) == Bare(v["entity_type"].str());
                    else if (n == "killed_by_entity")
                        pass = Bare(c.killer) == Bare(v["entity_type"].str());
                    else if (n == "passenger_of_entity")
                        pass = Bare(c.vehicle) == Bare(v["entity_type"].str());
                    else if (n == "has_variant")
                        pass = c.variant == v["value"].int64();
                    else if (n == "has_mark_variant")
                        pass = c.markVariant == v["value"].int64();
                    if (!pass)
                        return false;
                }
                return true;
            }
            void functions(Raw& d, const V& a) {
                for (const auto& v : a.items()) {
                    if (!conditions(v["conditions"]))
                        continue;
                    auto n = Bare(v["function"].str());
                    if (n == "set_count")
                        d.count = integer(v["count"]);
                    else if (n == "looting_enchant" && c.looting > 0) {
                        d.count =
                            std::min(4096, d.count + static_cast<int>(std::lround(
                                                         std::clamp(c.looting, 0, 255) * real(v["count"]))));
                        if (!v["limit"].isNull() && v["limit"].int64() > 0)
                            d.count = std::min(d.count, static_cast<int>(v["limit"].int64()));
                    } else if (n == "set_data")
                        d.meta = integer(v["data"]);
                    else if (n == "set_damage")
                        d.durability = real(v["damage"]);
                    else if (n == "random_aux_value")
                        d.meta = integer(v["values"]);
                    else if (n == "set_data_from_color_index")
                        d.meta = std::clamp(c.color, 0, 15);
                    else if (n == "furnace_smelt")
                        d.smelt = true;
                    else if (n == "explosion_decay" && c.explosionRadius > 0) {
                        int kept = 0;
                        for (int i = 0; i < d.count; ++i)
                            if (unit() < 1.0 / c.explosionRadius)
                                ++kept;
                        d.count = kept;
                    } else if (n == "set_potion")
                        d.meta = Potion(v["id"].str());
                    else if (n == "set_ominous_bottle_amplifier")
                        d.meta = integer(v["amplifier"]);
                    else if (n == "set_armor_trim") {
                        d.item.trimMaterial = Bare(v["material"].str());
                        d.item.trimPattern = Bare(v["pattern"].str());
                    } else if (n == "enchant_with_levels" || n == "enchant_randomly") {
                        int aux = d.meta;
                        const auto item = ItemName(d.name, aux);
                        const auto* id = BlockCatalog::Instance().ItemByName(item);
                        if (!id) {
                            d.invalid = true;
                            continue;
                        }
                        const bool single = n == "enchant_randomly";
                        d.item.enchants = RandomLootEnchants(id->networkId, single ? 0 : integer(v["levels"]),
                                                             v["treasure"].boolean(), single, rng);
                    } else if (n == "specific_enchants")
                        for (const auto& e : v["enchants"].items())
                            d.item.enchants.emplace_back(static_cast<int16_t>(EnchantId(e["id"].str())),
                                                         static_cast<int16_t>(integer(e["level"])));
                }
            }
            bool table(const std::string& key, std::vector<Raw>& out, int depth = 0) {
                if (depth >= 12)
                    return false;
                const auto it = tables.find(key);
                if (it == tables.end())
                    return false;
                const V v = it->second.root();
                const size_t start = out.size();
                for (const auto& p : v["pools"].items()) {
                    if (!conditions(p["conditions"]))
                        continue;
                    const int rolls = integer(p["rolls"]);
                    const size_t begin = out.size();
                    for (int i = 0; i < rolls; ++i) {
                        std::vector<std::pair<V, int>> candidates;
                        int64_t total = 0;
                        for (const auto& e : p["entries"].items()) {
                            if (!conditions(e["conditions"]))
                                continue;
                            const int weight = std::max(0, static_cast<int>(e["weight"].int64(1)) +
                                                               static_cast<int>(e["quality"].int64()) *
                                                                   std::clamp(c.luck, -100, 100));
                            if (weight) {
                                candidates.push_back({e, weight});
                                total += weight;
                            }
                        }
                        if (!total)
                            continue;
                        int64_t pick = std::uniform_int_distribution<int64_t>(0, total - 1)(rng);
                        for (auto [e, w] : candidates) {
                            pick -= w;
                            if (pick >= 0)
                                continue;
                            auto type = Bare(e["type"].str());
                            const size_t first = out.size();
                            if (type == "item") {
                                Raw d;
                                d.name = e["name"].str();
                                out.push_back(std::move(d));
                            } else if (type == "loot_table" && !table(Key(e["name"].str()), out, depth + 1))
                                return false;
                            for (size_t j = first; j < out.size(); ++j)
                                functions(out[j], e["functions"]);
                            break;
                        }
                        if (out.size() > 4096)
                            return false;
                    }
                    for (size_t j = begin; j < out.size(); ++j)
                        functions(out[j], p["functions"]);
                }
                for (size_t j = start; j < out.size(); ++j)
                    functions(out[j], v["functions"]);
                return true;
            }
        };
    }
    Coverage Load(const std::string& pack) {
        tables.clear();
        supported.clear();
        Coverage result;
        if (pack.empty())
            return result;
        const fs::path root = fs::path(pack) / "loot_tables";
        std::error_code ec;
        if (!fs::is_directory(root, ec))
            return result;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec),
             end;
             it != end && !ec; it.increment(ec)) {
            if (!it->is_regular_file(ec) || it->path().extension() != ".json")
                continue;
            if (it->file_size(ec) > 2 * 1024 * 1024 || ec)
                continue;
            std::ifstream in(it->path());
            std::ostringstream text;
            text << in.rdbuf();
            auto table = json::Document::Parse(text.str());
            if (!table)
                continue;
            auto key = Key(it->path().lexically_relative(root).generic_string());
            // BDS deliberately represents no-loot tables by empty objects.
            if (table->root().isObject() && table->root().empty())
                table = json::Document::Parse(R"({"pools": []})");
            if (!table->root()["pools"].isArray())
                continue;
            tables.emplace(key, std::move(*table));
            ++result.read;
        }
        for (const auto& [key, v] : tables) {
            std::set<std::string> stack;
            if (TableValid(key, stack))
                supported.insert(key);
        }
        result.supported = supported.size();
        return result;
    }
    bool Supported(std::string_view key) {
        return supported.contains(Key(std::string(key)));
    }
    void OverrideLegacy(std::string_view key, bool active) {
        if (active)
            overrides.insert(Key(std::string(key)));
        else
            overrides.erase(Key(std::string(key)));
    }
    bool LegacyOverride(std::string_view key) {
        return overrides.contains(Key(std::string(key)));
    }
    std::optional<std::vector<ItemStack>> Roll(std::string_view key, const Context& c, std::mt19937& rng) {
        const auto k = Key(std::string(key));
        if (!supported.contains(k) || overrides.contains(k))
            return std::nullopt;
        auto copy = rng;
        Roller r{c, copy};
        std::vector<Raw> raw;
        std::vector<ItemStack> out;
        if (!r.table(k, raw))
            return std::nullopt;
        for (auto& d : raw) {
            if (d.invalid)
                return std::nullopt;
            if (d.count <= 0)
                continue;
            auto n = ItemName(d.name, d.meta);
            if (n.empty())
                return std::nullopt;
            if (d.smelt) {
                static const std::map<std::string, std::string> cooked = {
                    {"beef", "cooked_beef"},       {"porkchop", "cooked_porkchop"},
                    {"chicken", "cooked_chicken"}, {"mutton", "cooked_mutton"},
                    {"rabbit", "cooked_rabbit"},   {"cod", "cooked_cod"},
                    {"salmon", "cooked_salmon"},   {"potato", "baked_potato"},
                    {"kelp", "dried_kelp"}};
                if (auto it = cooked.find(Bare(n)); it != cooked.end())
                    n = "minecraft:" + it->second;
                else
                    return std::nullopt;
            }
            if (!d.item.enchants.empty() && n == "minecraft:book")
                n = "minecraft:enchanted_book";
            const auto* item = BlockCatalog::Instance().ItemByName(n);
            if (!item || d.meta < 0 || d.meta > 65535)
                return std::nullopt;
            d.item.networkId = item->networkId;
            d.item.meta = static_cast<uint16_t>(d.meta);
            // BDS set_damage is the fraction of durability remaining, not damage used.
            if (d.durability) {
                const int max = MaxDurability(item->networkId);
                if (max > 0)
                    d.item.damage = static_cast<uint16_t>(
                        std::clamp(static_cast<int>((1.0 - *d.durability) * max), 0, max));
            }
            const int limit = std::max(1, MaxStack(item->networkId));
            for (int left = d.count; left > 0;) {
                d.item.count = static_cast<uint16_t>(std::min(left, limit));
                left -= d.item.count;
                out.push_back(d.item);
                if (out.size() > 8192)
                    return std::nullopt;
            }
        }
        rng = copy;
        return out;
    }
    std::string EntityTable(std::string_view id, bool sheared, int size, int variant) {
        auto n = Bare(std::string(id));
        if (n == "sheep" && sheared)
            n = "sheep_sheared";
        else if (n == "slime" && size > 0)
            return "empty";
        else if (n == "magma_cube" && size == 0)
            return "empty";
        // Size-dependent salmon tables cannot be selected without the actual component group.
        else if (n == "salmon")
            return {};
        else if (n == "cod")
            n = "fish";
        else if (n == "snow_golem")
            n = "snowman";
        else if (n == "wither")
            n = "wither_boss";
        else if (n == "vindicator")
            n = "vindication_illager";
        else if (n == "cave_spider")
            n = "spider";
        else if (n == "husk" || n == "zombie_villager" || n == "zombie_villager_v2")
            n = "zombie";
        else if (n == "piglin_brute")
            n = "piglin";
        else if (n == "donkey" || n == "mule")
            n = "horse";
        else if (n == "trader_llama")
            n = "llama";
        else if (n == "turtle")
            n = "sea_turtle";
        (void)variant;
        return "entities/" + n;
    }
}
