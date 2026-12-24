#pragma once
#include "world/actor/mob/MobItems.hpp"
#include "world/actor/system/System.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <string>

namespace perlin::server::actor {
    inline void layEggs(Self<ReadWrite<LaysEggs>, Read<Position>, Without<Baby>> self, Shared<Level> level,
                        SharedWrite<Random> random) {
        const auto [eggs, position] = *self;
        if (eggs.ticks < 0) {
            eggs.ticks = 6000 + random->below(6001);
        }
        if (--eggs.ticks <= 0) {
            level->dropItem(stackOf("minecraft:egg", 1), position.x, position.y + 0.5, position.z, 0, 0.15,
                            0);
            eggs.ticks = -1;
        }
    }

    inline void stopGrazing(Self<Read<Grazing>, Maybe<OnGround, Panicking>> self, Change<Grazing> grazing) {
        if (!self.has<OnGround>() || self.has<Panicking>()) {
            grazing.remove(self);
        }
    }

    // A shorn sheep eats grass, and its wool grows back.
    inline void
    graze(Self<Read<Position>, Read<ActorId>, Has<Woolly, Sheared, OnGround>, Without<Panicking>> self,
          Reach<Grazing> meals, Change<Grazing> grazing, Change<Sheared> sheared, Shared<Level> level,
          SharedWrite<Random> random, SharedWrite<Outbox> outbox) {
        constexpr int kEatGrass = 10, kMealTicks = 36;
        const auto [position, id] = *self;
        const auto at = blockAt(position);
        const std::string below = BlockRegistry::Instance().Name(level->block(at.x, at.y - 1, at.z));
        const std::string here = BlockRegistry::Instance().Name(level->block(at));
        const bool plant = here == "minecraft:short_grass" || here == "minecraft:tallgrass" ||
                           here == "minecraft:short_dry_grass" || here == "minecraft:tall_dry_grass";
        const bool grass = plant || below == "minecraft:grass_block";
        if (auto* meal = meals.find<Grazing>(self)) {
            if (--meal->ticks > 0) {
                return;
            }
            grazing.remove(self);
            if (!grass) {
                return;
            }
            if (level->rule("mobgriefing")) {
                if (plant) {
                    level->setBlock(at.x, at.y, at.z, BlockRegistry::kAir);
                } else {
                    level->setBlock(at.x, at.y - 1, at.z,
                                    BlockCatalog::Instance().DefaultBlock("minecraft:dirt"));
                }
            }
            sheared.remove(self);
        } else if (grass && random->oneIn(1000)) {
            grazing.put(self, {kMealTicks});
            outbox->events.push_back({id.value, kEatGrass});
        }
    }
}
