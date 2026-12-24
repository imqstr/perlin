#include "server/blocks/LevelBlocks.hpp"

#include "server/blocks/BlockUpdates.hpp"
#include "server/level/Dimensions.hpp"
#include "server/level/WorldClock.hpp"
#include "world/level/block/PistonArm.hpp"
#include "world/level/block/Waterlog.hpp"

namespace perlin::server {
    LevelBlocks::LevelBlocks(Dimensions& dimensions, BlockUpdates& updates, const WorldClock& clock)
        : dimensions(dimensions), updates(updates), clock(clock) {}

    std::optional<uint16_t> LevelBlocks::Read(const BlockPos& at) const {
        const auto range = RangeOf(at.dimension);
        const ChunkManager* world = dimensions.Loaded(at.dimension);
        if (!world || at.y < range.minY || at.y > range.MaxY())
            return std::nullopt;
        const ChunkColumn* column = world->Column(at.x >> 4, at.z >> 4);
        return column ? std::optional(column->Get(at.x & 15, at.y, at.z & 15)) : std::nullopt;
    }

    uint16_t LevelBlocks::ReadLiquid(const BlockPos& at) const {
        const ChunkManager* world = dimensions.Loaded(at.dimension);
        return world ? world->GetLiquid(at.x, at.y, at.z) : BlockRegistry::kAir;
    }

    void LevelBlocks::Write(const BlockPos& at, uint16_t block, BlockWrite how) {
        ChunkManager& world = dimensions.World(at.dimension);
        const uint16_t before = world.GetBlock(at.x, at.y, at.z);
        if (!world.SetBlock(at.x, at.y, at.z, block) || how == BlockWrite::Silent)
            return;
        if (how == BlockWrite::Clients) {
            updates.Add(at, block);
            return;
        }
        // Water stays where a waterlogged block is removed, and goes where the new block cannot hold it.
        const uint16_t liquid = world.GetLiquid(at.x, at.y, at.z);
        if (liquid != BlockRegistry::kAir && !waterlog::Holds(block)) {
            world.SetLiquid(at.x, at.y, at.z, BlockRegistry::kAir);
            updates.Add(at, BlockRegistry::kAir, 1);
            if (block == BlockRegistry::kAir) {
                block = liquid;
                world.SetBlock(at.x, at.y, at.z, block);
            }
        }
        updates.Add(at, block);
        // An arm changes what its piston's block actor says, also across a chunk border.
        for (const uint16_t changed : {before, block})
            if (const auto arm = DecodePiston(changed); arm && arm->head) {
                const BlockPos base = at.Offset(-arm->x, -arm->y, -arm->z);
                const uint16_t behind = world.GetBlock(base.x, base.y, base.z);
                if (const auto piston = DecodePiston(behind); piston && !piston->head) {
                    updates.Add(base, behind);
                    if (const auto entry = world.Peek(base.Chunk()))
                        ++entry->column.version;
                }
            }
        for (const Listener& listener : listeners)
            listener({at, before, block, how == BlockWrite::Placed});
    }

    void LevelBlocks::WriteLiquid(const BlockPos& at, uint16_t liquid) {
        if (dimensions.World(at.dimension).SetLiquid(at.x, at.y, at.z, liquid))
            updates.Add(at, liquid, 1);
    }

    void LevelBlocks::Schedule(BlockTick kind, const BlockPos& at, int delay) {
        ticks.Add(kind, at, clock.tick + static_cast<uint64_t>(delay));
    }

    std::vector<BlockPos> LevelBlocks::TakeDue(BlockTick kind, size_t budget) {
        return ticks.Take(kind, clock.tick, budget);
    }
}
