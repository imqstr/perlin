#pragma once
#include "server/blocks/BlockWorld.hpp"

#include <array>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace perlin::server {
    // The block ticks that are still to come, in the order they were asked for.
    class ScheduledTicks {
    public:
        void Add(BlockTick kind, const BlockPos& at, uint64_t due);
        // Takes out what is due. More than `budget` waits for the next call.
        std::vector<BlockPos> Take(BlockTick kind, uint64_t now, size_t budget = SIZE_MAX);

    private:
        struct Entry {
            BlockPos at;
            uint64_t due;
        };
        struct Lane {
            size_t limit;
            bool unique; // a block waits only once
            std::vector<Entry> entries;
            std::unordered_set<BlockPos, BlockPosHash> waiting;
        };
        std::array<Lane, 3> lanes{
            {{1 << 16, false, {}, {}}, {1 << 16, false, {}, {}}, {1 << 20, true, {}, {}}}};
    };
}
