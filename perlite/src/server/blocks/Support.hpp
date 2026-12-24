#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"

#include <span>
#include <vector>

namespace perlin::server {
    class BlockDrops;
    class GameRules;
    class PlayerList;

    // A block that is about to be placed.
    struct PlannedBlock {
        BlockPos at;
        uint16_t block = 0;
        bool water = false;
    };

    // Plants, torches, rails and the like break when the block they stand on or hang from goes.
    class Support {
    public:
        Support(LevelBlocks& blocks, const BlockRuleTable& table, const GameRules& rules, BlockDrops& drops,
                const PlayerList& players);

        void OnBlockChanged(const BlockChange& change);
        void Tick();
        // Whether the block can stay there, with `planned` in place.
        bool Holds(const BlockPos& at, uint16_t block, std::span<const PlannedBlock> planned = {}) const;
        // Breaking one half of a door, tall plant or bed takes the other half with it.
        void BreakOtherHalf(const BlockPos& at, uint16_t broken);

    private:
        LevelBlocks& blocks;
        const BlockRuleTable& table;
        const GameRules& rules;
        BlockDrops& drops;
        const PlayerList& players;
        std::vector<BlockPos> queue;
    };
}
