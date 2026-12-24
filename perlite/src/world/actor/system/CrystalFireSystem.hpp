#pragma once
#include "world/actor/system/System.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

namespace perlin::server::actor {
    // A crystal on its base keeps a fire burning under it in the End.
    inline void lightCrystalBase(Self<Read<EndCrystal>, Read<Position>, Read<Age>> self,
                                 Shared<Level> level) {
        const auto [crystal, position, age] = *self;
        if (!crystal.showBase || level->dimension != kEnd || age.ticks % 20 != 0) {
            return;
        }
        const auto at = blockAt(position);
        if (level->block(at) == BlockRegistry::kAir) {
            level->setBlock(at.x, at.y, at.z, BlockCatalog::Instance().DefaultBlock("minecraft:fire"));
        }
    }
}
