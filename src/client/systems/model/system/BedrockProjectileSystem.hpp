#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void flyBedrockProjectiles(Query<ReadWrite<Actor>, ReadWrite<Projectile>, Without<Collected>> projectiles,
                               Shared<BlockCollision> blocks);
}
