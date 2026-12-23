#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::server::bedrock {
    // What may appear where. The actor simulation picks the candidate position and limits populations.
    class SpawnRules {
    public:
        enum class Category : uint8_t { Creature, Monster, Water, Ambient };
        struct Context {
            int biome = -1, y = 0, brightness = 15, difficulty = 1;
            bool surface = true, underwater = false;
            std::string_view ground;
        };
        struct Range {
            int min, max;
            bool Contains(int v) const {
                return v >= min && v <= max;
            }
        };
        struct Rule {
            std::string type;
            Category category = Category::Creature;
            int weight = 1, minCount = 1, maxCount = 1;
            Range brightness{0, 15}, heights{-64, 319};
            bool onSurface = true, underground = false, underwater = false;
            std::span<const std::string_view> ground; // any block when empty
            bool Matches(const Context& ctx) const;
        };
        SpawnRules();
        std::span<const size_t> Candidates(int netBiome) const;
        const Rule& At(size_t index) const {
            return rules[index];
        }
        bool Empty() const {
            return rules.empty();
        }
        size_t Size() const {
            return rules.size();
        }

    private:
        std::vector<Rule> rules;
        std::array<std::vector<size_t>, 256> byBiome;
    };
}
