#include "world/level/levelgen/bedrock/SpawnRules.hpp"
#include "world/level/levelgen/bedrock/Biomes.hpp"

#include <algorithm>
#include <optional>
#include <set>

namespace perlin::server::bedrock {
    namespace {
        using V = json::View;
        using Category = SpawnRules::Category;
        using Tags = std::set<std::string, std::less<>>;
        bool Has(const V& obj, std::string_view key) {
            return obj.contains(key);
        }
        // Unknown tests never become true by falling through a negation.
        std::optional<bool> BiomeMatch(const V& f, const Tags& tags) {
            if (f.isNull())
                return true;
            if (f.isArray()) {
                bool result = true;
                for (const auto& v : f.items()) {
                    const auto match = BiomeMatch(v, tags);
                    if (!match)
                        return std::nullopt;
                    result &= *match;
                }
                return result;
            }
            if (!f.isObject())
                return std::nullopt;
            if (Has(f, "test")) {
                if (f["test"].str() != "has_biome_tag" || !f["value"].isString())
                    return std::nullopt;
                const bool have = tags.contains(f["value"].str());
                const auto op = f["operator"].str("==");
                if (op == "==" || op == "equals")
                    return have;
                if (op == "!=" || op == "not")
                    return !have;
                return std::nullopt;
            }
            bool result = true;
            for (const auto& [op, children] : f.members()) {
                if (!children.isArray() || (op != "all_of" && op != "any_of" && op != "none_of"))
                    return std::nullopt;
                bool any = false, all = true;
                for (const auto& child : children.items()) {
                    const auto match = BiomeMatch(child, tags);
                    if (!match)
                        return std::nullopt;
                    any |= *match;
                    all &= *match;
                }
                result &= op == "all_of" ? all : op == "any_of" ? any : !any;
            }
            return result;
        }
        bool Supported(const V& c) {
            static const Tags known = {"minecraft:biome_filter",
                                       "minecraft:weight",
                                       "minecraft:herd",
                                       "minecraft:spawns_on_surface",
                                       "minecraft:spawns_underground",
                                       "minecraft:spawns_underwater",
                                       "minecraft:brightness_filter",
                                       "minecraft:difficulty_filter",
                                       "minecraft:height_filter",
                                       "minecraft:distance_filter",
                                       "minecraft:density_limit",
                                       "minecraft:spawns_on_block_filter",
                                       "minecraft:spawns_on_block_prevented_filter",
                                       "minecraft:permute_type"};
            for (const auto& [key, value] : c.members()) {
                (void)value;
                if (!known.contains(key))
                    return false;
            }
            return true;
        }
        bool BlockListed(const V& f, std::string_view block) {
            if (f.isString())
                return f.str() == block;
            for (const auto& b : f.items())
                if (b.isString() && b.str() == block)
                    return true;
            return false;
        }
        bool InRange(const V& f, double n, double min, double max) {
            return f.isNull() || (n >= f["min"].number(min) && n <= f["max"].number(max));
        }
        int Difficulty(std::string_view s, int fallback) {
            if (s == "peaceful")
                return 0;
            if (s == "easy")
                return 1;
            if (s == "normal")
                return 2;
            if (s == "hard")
                return 3;
            return fallback;
        }
    }

    SpawnRules::SpawnRules(const Pack& pack) {
        std::array<Tags, 256> tags;
        std::array<bool, 256> have{};
        for (int i = 0; i < kBiomeTableSize; ++i) {
            const auto& b = kBiomeTable[i];
            if (b.id < 0 || b.id >= 256)
                continue;
            const V c = pack.BiomeComponents(b.pack);
            if (!c)
                continue;
            have[b.id] = true;
            for (const auto& tag : c["minecraft:tags"]["tags"].items())
                if (tag.isString())
                    tags[b.id].insert(tag.str());
        }
        for (const auto& [id, document] : pack.SpawnRuleDocuments()) {
            const V body = document.root()["minecraft:spawn_rules"];
            const auto pop = body["description"]["population_control"].str();
            for (const auto& c : body["conditions"].items()) {
                Rule r;
                r.type = id;
                if (pop == "monster")
                    r.category = Category::Monster;
                else if (pop == "ambient")
                    r.category = Category::Ambient;
                else if (pop == "water_animal" || Has(c, "minecraft:spawns_underwater"))
                    r.category = Category::Water;
                else if (pop == "animal")
                    r.category = Category::Creature;
                else {
                    ++unsupported;
                    continue;
                }
                if (!Supported(c)) {
                    ++unsupported;
                    continue;
                }
                // Validate the filter structure before indexing it, even if no biome would match.
                if (!BiomeMatch(c["minecraft:biome_filter"], Tags{}).has_value()) {
                    ++unsupported;
                    continue;
                }
                r.weight = static_cast<int>(
                    std::clamp<int64_t>(c["minecraft:weight"]["default"].int64(1), 0, 100000));
                if (!r.weight)
                    continue;
                const auto& herd = c["minecraft:herd"];
                // Variant events are not executed by the actor engine; preserve the herd size bounds.
                if (herd.isArray() && !herd.empty()) {
                    r.minCount = 64;
                    r.maxCount = 1;
                    for (const auto& h : herd.items()) {
                        r.minCount = std::min(
                            r.minCount, static_cast<int>(std::clamp<int64_t>(h["min_size"].int64(1), 1, 64)));
                        r.maxCount = std::max(r.maxCount, static_cast<int>(std::clamp<int64_t>(
                                                              h["max_size"].int64(r.minCount), 1, 64)));
                    }
                } else {
                    r.minCount = static_cast<int>(std::clamp<int64_t>(herd["min_size"].int64(1), 1, 64));
                    r.maxCount = static_cast<int>(
                        std::clamp<int64_t>(herd["max_size"].int64(r.minCount), r.minCount, 64));
                }
                r.maxCount = std::max(r.minCount, r.maxCount);
                const auto& density = c["minecraft:density_limit"];
                r.surfaceLimit =
                    static_cast<int>(std::clamp<int64_t>(density["surface"].int64(-1), -1, 10000));
                r.undergroundLimit =
                    static_cast<int>(std::clamp<int64_t>(density["underground"].int64(-1), -1, 10000));
                for (const auto& v : c["minecraft:permute_type"].items()) {
                    const int w = static_cast<int>(std::clamp<int64_t>(v["weight"].int64(0), 0, 100000));
                    if (w)
                        r.variants.push_back({v["entity_type"].str(id), w});
                }
                r.condition = c;
                const size_t index = rules.size();
                for (size_t b = 0; b < tags.size(); ++b)
                    if (have[b] && BiomeMatch(c["minecraft:biome_filter"], tags[b]).value_or(false))
                        byBiome[b].push_back(index);
                rules.push_back(std::move(r));
            }
        }
    }
    std::span<const size_t> SpawnRules::Candidates(int netBiome) const {
        if (netBiome < 0 || netBiome >= static_cast<int>(byBiome.size()))
            return {};
        return byBiome[static_cast<size_t>(netBiome)];
    }
    bool SpawnRules::Rule::Matches(const Context& ctx) const {
        const V& c = condition;
        if (Has(c, "minecraft:spawns_underwater") != ctx.underwater)
            return false;
        if (ctx.surface ? !Has(c, "minecraft:spawns_on_surface") : !Has(c, "minecraft:spawns_underground"))
            return false;
        if (category == Category::Monster && ctx.difficulty == 0)
            return false;
        if (!InRange(c["minecraft:brightness_filter"], ctx.brightness, 0, 15) ||
            !InRange(c["minecraft:height_filter"], ctx.y, -64, 319) ||
            !InRange(c["minecraft:distance_filter"], ctx.playerDistance, 0, 1e9))
            return false;
        const auto& d = c["minecraft:difficulty_filter"];
        if (ctx.difficulty < Difficulty(d["min"].str(), 0) || ctx.difficulty > Difficulty(d["max"].str(), 3))
            return false;
        const auto& allowed = c["minecraft:spawns_on_block_filter"];
        if (!allowed.isNull() && !BlockListed(allowed, ctx.ground))
            return false;
        if (BlockListed(c["minecraft:spawns_on_block_prevented_filter"], ctx.ground))
            return false;
        return true;
    }
    std::string SpawnRules::Rule::ChooseType(std::mt19937& random) const {
        int64_t total = 0;
        for (const auto& v : variants)
            total += v.weight;
        if (!total)
            return type;
        auto p = std::uniform_int_distribution<int64_t>(0, total - 1)(random);
        for (const auto& v : variants)
            if ((p -= v.weight) < 0)
                return v.type;
        return type;
    }
}
