#pragma once
#include "server/blocks/BlockRules.hpp"
#include "server/blocks/LevelBlocks.hpp"

namespace perlin::server {
    class BlockDrops;
    class PlayerList;

    // Water and lava settle their level from their neighbours, fall, and spread sideways towards the
    // nearest drop. Water held by a waterlogged block spreads like a source.
    class Fluids {
    public:
        using Kind = BlockRules::Fluid;

        Fluids(LevelBlocks& blocks, const BlockRuleTable& table, BlockDrops& drops,
               const PlayerList& players);

        void OnBlockChanged(const BlockChange& change) {
            Wake(change.at);
        }
        // The fluids at and around a place look again.
        void Wake(const BlockPos& at);
        void Tick();

        // The block of a fluid at a depth: a source is still, the rest flows.
        static uint16_t Block(Kind kind, int depth);

    private:
        struct Level {
            Kind kind = Kind::None;
            int depth = 0;
        };
        struct Flow;

        Level LevelAt(const BlockPos& at) const;
        void FlowAt(const BlockPos& at);
        bool Harden(const BlockPos& at, int depth);
        bool Fall(const BlockPos& at, Kind kind);
        void Spread(const BlockPos& at, Flow flow, int depth);
        // A fluid takes the place of what is there.
        void Flood(const BlockPos& at, Kind kind, int depth);
        void Fizz(const BlockPos& at, const char* into);

        LevelBlocks& blocks;
        const BlockRuleTable& table;
        BlockDrops& drops;
        const PlayerList& players;
    };
}
