#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"
#include "world/level/block/Blocks.hpp"

#include <random>
#include <string>

namespace perlin::server {
    class BlockDrops;
    class Dimensions;
    class GameRules;
    class PlayerList;
    class Weather;
    struct ServerConfig;

    // Each tick a few random blocks in every section around the players change by themselves: crops
    // grow, saplings become trees, grass spreads, leaves decay, copper ages.
    class RandomTicks {
    public:
        RandomTicks(const ServerConfig& config, const Dimensions& dimensions, const PlayerList& players,
                    LevelBlocks& blocks, const BlockRuleTable& table, const GameRules& rules,
                    const Weather& weather, BlockDrops& drops);

        void Tick();

    private:
        void TickBlock(const BlockPos& at, uint16_t block);
        void GrowCrop(const BlockPos& at, uint16_t block);
        void GrowStem(const BlockPos& at, uint16_t block);
        void DryFarmland(const BlockPos& at, uint16_t block);
        void GrowSapling(const BlockPos& at, uint16_t block);
        void SpreadGrass(const BlockPos& at, uint16_t block);
        void GrowColumn(const BlockPos& at, uint16_t block);
        void DecayLeaves(const BlockPos& at, uint16_t block);
        void GrowKelp(const BlockPos& at, uint16_t block);
        void AgeCopper(const BlockPos& at, uint16_t block);
        void GrowAmethyst(const BlockPos& at);
        // Adds one to a number state below `limit`, one time in `oneIn`.
        void Raise(const BlockPos& at, uint16_t block, const char* state, int limit, int oneIn);
        bool GrowTree(const BlockPos& at, std::string wood);

        bool Chance(int oneIn);
        // A block outside the loaded world counts as one that nothing passes.
        const BlockRules& RulesAt(const BlockPos& at) const;
        bool IsAir(const BlockPos& at) const {
            return blocks.Read(at) == BlockRegistry::kAir;
        }

        const ServerConfig& config;
        const Dimensions& dimensions;
        const PlayerList& players;
        LevelBlocks& blocks;
        const BlockRuleTable& table;
        const GameRules& rules;
        const Weather& weather;
        BlockDrops& drops;
        std::mt19937 rng{std::random_device{}()};
    };
}
