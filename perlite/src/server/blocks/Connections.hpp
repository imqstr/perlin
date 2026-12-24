#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"

namespace perlin::server {
    class Dimensions;

    // Bars, panes, fences and walls carry their connections as block states, worked out from the
    // blocks beside them.
    class Connections {
    public:
        Connections(LevelBlocks& blocks, const Dimensions& dimensions, const BlockRuleTable& rules);

        void OnBlockChanged(const BlockChange& change);
        // A chunk fresh from the generator, and the edges of the loaded chunks beside it.
        void JoinChunk(int dimension, ChunkPos pos);

    private:
        bool Connects(uint16_t block) const;
        bool Joins(BlockRules::Joint mine, uint16_t neighbour, int side) const;
        bool Covers(uint16_t above, int side) const;
        uint16_t StateAt(const BlockPos& at, uint16_t self) const;
        void Refresh(const BlockPos& at);

        LevelBlocks& blocks;
        const Dimensions& dimensions;
        const BlockRuleTable& rules;
    };
}
