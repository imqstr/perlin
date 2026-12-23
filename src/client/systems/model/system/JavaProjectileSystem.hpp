#pragma once
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "client/systems/model/component/ProjectileView.hpp"
#include "client/systems/model/component/Transform.hpp"
#include "client/systems/model/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void flyJavaProjectiles(Query<ReadWrite<ProjectileView>, ReadWrite<Transform>, ReadWrite<Velocity>,
                                  ReadWrite<Projectile>, Without<Collected>>
                                projectiles,
                            Shared<BlockCollision> blocks);
}
