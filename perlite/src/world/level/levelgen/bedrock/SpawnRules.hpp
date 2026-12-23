#pragma once

#include "world/level/levelgen/bedrock/Pack.hpp"
#include <array>
#include <random>
#include <span>
#include <string_view>

namespace perlin::server::bedrock {
    // A subset of the vanilla spawn-rule conditions. The actor simulation supplies its own
    // candidate position, light approximation, nearby-player distance and population limits.
    class SpawnRules {
    public:
        enum class Category { Creature, Monster, Water, Ambient };
        struct Context {
            int biome = -1, y = 0, brightness = 15, difficulty = 1;
            bool surface = true, underwater = false;
            double playerDistance = 0;
            std::string_view ground;
        };
        struct Variant {
            std::string type;
            int weight = 0;
        };
        struct Rule {
            std::string type;
            Category category = Category::Creature;
            int weight = 1, minCount = 1, maxCount = 1;
            int surfaceLimit = -1, undergroundLimit = -1;
            json::View condition; // inside the pack
            std::vector<Variant> variants;
            std::string ChooseType(std::mt19937& random) const;
            bool Matches(const Context& ctx) const;
        };
        explicit SpawnRules(const Pack& pack);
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
        size_t Unsupported() const {
            return unsupported;
        }

    private:
        std::vector<Rule> rules;
        std::array<std::vector<size_t>, 256> byBiome;
        size_t unsupported = 0;
    };
}
