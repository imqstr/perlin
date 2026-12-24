#pragma once
#include "server/blocks/BlockWorld.hpp"
#include "server/blocks/ScheduledTicks.hpp"

#include <functional>
#include <vector>

namespace perlin::server {
    class BlockUpdates;
    class Dimensions;
    struct WorldClock;

    struct BlockChange {
        BlockPos at;
        uint16_t before = 0, after = 0;
        bool placed = false;
    };

    // The blocks of the loaded chunks. A change reaches the clients and then every listener, in the
    // order in which they were added.
    class LevelBlocks final : public BlockWorld {
    public:
        using Listener = std::function<void(const BlockChange&)>;

        LevelBlocks(Dimensions& dimensions, BlockUpdates& updates, const WorldClock& clock);

        void OnChange(Listener listener) {
            listeners.push_back(std::move(listener));
        }

        std::optional<uint16_t> Read(const BlockPos& at) const override;
        uint16_t ReadLiquid(const BlockPos& at) const override;
        void Write(const BlockPos& at, uint16_t block, BlockWrite how = BlockWrite::Neighbours) override;
        void WriteLiquid(const BlockPos& at, uint16_t liquid) override;
        void Schedule(BlockTick kind, const BlockPos& at, int delay) override;
        std::vector<BlockPos> TakeDue(BlockTick kind, size_t budget = SIZE_MAX);

    private:
        Dimensions& dimensions;
        BlockUpdates& updates;
        const WorldClock& clock;
        ScheduledTicks ticks;
        std::vector<Listener> listeners;
    };
}
