#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/combat/Potions.hpp"
#include "world/actor/projectile/Clouds.hpp"
#include "world/actor/projectile/PotionEffects.hpp"

namespace perlin::server::actor {
    void spreadClouds(Query<Has<Creature>, Maybe<Creature, Dying, Dragon, Position, ActorId>> mobs,
                      SharedWrite<Clouds> clouds, Shared<Level> level, SharedWrite<Random> random,
                      Neighbours neighbours, Potions potions, Combat combat);
}
