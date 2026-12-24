#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"

#include <random>

namespace perlin::server {
    class ActorWorlds;
    class GameRules;
    class Weather;

    // Burns the flammable blocks around it, spreads, and goes out when nothing feeds it. Every fire
    // block is ticked each 30 to 40 game ticks.
    class Fire {
    public:
        Fire(LevelBlocks& blocks, const BlockRuleTable& table, const GameRules& rules, const Weather& weather,
             ActorWorlds& actors);

        // Sets fire to an air block that has something to burn or stand on.
        bool Light(const BlockPos& at);
        void Tick();

    private:
        bool Chance(int oneIn);
        const BlockRules& RulesAt(const BlockPos& at) const;
        // The most a block beside `at` spreads fire.
        int Fuel(const BlockPos& at) const;
        void Burn(const BlockPos& at, uint16_t fire);
        void BurnAway(const BlockPos& at, int age, int outOf);

        LevelBlocks& blocks;
        const BlockRuleTable& table;
        const GameRules& rules;
        const Weather& weather;
        ActorWorlds& actors;
        std::mt19937 rng{std::random_device{}()};
    };
}
