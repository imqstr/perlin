#pragma once
#include "server/blocks/LevelBlocks.hpp"

#include <array>
#include <optional>

namespace perlin::server {
    // Rails bend and climb to meet the rails beside them.
    class Rails {
    public:
        explicit Rails(BlockWorld& blocks) : blocks(blocks) {}

        // The shape a rail takes when it is put down at a place.
        uint16_t ShapeFor(const BlockPos& at, uint16_t block) const;
        void OnBlockChanged(const BlockChange& change);

        // Where the block under a climbing rail's upper end is, seen from the rail.
        static std::optional<std::array<int, 3>> SlopeSupport(uint16_t block);

    private:
        BlockWorld& blocks;
    };
}
