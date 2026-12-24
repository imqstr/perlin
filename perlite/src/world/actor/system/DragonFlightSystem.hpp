#pragma once
#include "world/actor/system/System.hpp"
#include "world/actor/projectile/Clouds.hpp"

namespace perlin::server::actor {
    // What the dragon does in its present phase, and which phase comes next.
    void flyDragon(Self<ReadWrite<Dragon>, ReadWrite<Orbit>, ReadWrite<Position>, ReadWrite<Velocity>,
                        ReadWrite<Rotation>, Read<ActorId>, Maybe<Target>>
                       self,
                   Change<Target> targets, Change<Sitting> sitting, Shared<Level> level,
                   SharedWrite<Random> random, SharedWrite<Clouds> clouds, SharedWrite<Outbox> outbox,
                   Spawner spawner);
}
