#pragma once
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/CollisionBox.hpp"
#include "client/systems/model/component/PreviousTransform.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "client/systems/model/component/ProjectileView.hpp"
#include "client/systems/model/component/Transform.hpp"
#include "client/systems/model/component/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void flyBedrockProjectiles(
        Query<ReadWrite<ProjectileView>, ReadWrite<Transform>, ReadWrite<PreviousTransform>,
              ReadWrite<Velocity>, ReadWrite<Projectile>, Without<Collected>, Maybe<CollisionBox>>
            projectiles,
        Shared<BlockCollision> blocks);
}
