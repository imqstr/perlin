#include "server/blocks/Gravity.hpp"

#include "world/actor/ActorManager.hpp"
#include "world/level/block/Blocks.hpp"

namespace perlin::server {
    void Gravity::OnBlockChanged(const BlockChange& change) {
        if (change.at.dimension != kOverworld)
            return;
        blocks.Schedule(BlockTick::Fall, change.at, 2);
        blocks.Schedule(BlockTick::Fall, change.at.Up(), 2);
    }

    void Gravity::Tick() {
        for (const BlockPos& at : blocks.TakeDue(BlockTick::Fall)) {
            const auto block = blocks.Read(at);
            const auto below = blocks.Read(at.Down());
            if (!block || !below || !FallsWithGravity(*block) || !FallingFree(*below))
                continue;
            blocks.Write(at, BlockRegistry::kAir);
            actors.Spawn().fallingBlock(at.x + 0.5, at.y, at.z + 0.5, *block);
        }
    }
}
