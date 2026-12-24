#pragma once
#include "world/level/BlockPos.hpp"

#include <cstdint>
#include <optional>

namespace perlin::server {
    // Who hears that a block was written.
    enum class BlockWrite : uint8_t {
        Silent,
        Clients,
        Neighbours, // and the clients
        Placed      // as Neighbours, for a block that was just put down
    };

    enum class BlockTick : uint8_t { Fall, Burn, Flow };

    // The blocks of the world as the block rules read and change them.
    class BlockWorld {
    public:
        virtual ~BlockWorld() = default;

        // Nothing outside the world and where no chunk is loaded.
        virtual std::optional<uint16_t> Read(const BlockPos& at) const = 0;
        // The water around a waterlogged block.
        virtual uint16_t ReadLiquid(const BlockPos& at) const = 0;
        virtual void Write(const BlockPos& at, uint16_t block, BlockWrite how = BlockWrite::Neighbours) = 0;
        virtual void WriteLiquid(const BlockPos& at, uint16_t liquid) = 0;
        virtual void Schedule(BlockTick kind, const BlockPos& at, int delay) = 0;
    };
}
