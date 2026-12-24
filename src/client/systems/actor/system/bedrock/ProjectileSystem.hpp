#pragma once
#include "client/systems/actor/component/shared/BlockCollision.hpp"
#include "client/systems/actor/component/shared/Collected.hpp"
#include "client/systems/actor/component/shared/CollisionBox.hpp"
#include "client/systems/actor/component/shared/PreviousTransform.hpp"
#include "client/systems/actor/component/shared/Projectile.hpp"
#include "client/systems/actor/component/shared/ProjectileView.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "client/systems/actor/component/shared/Velocity.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void flyBedrockProjectiles(
        Query<ReadWrite<ProjectileView>, ReadWrite<Transform>, ReadWrite<PreviousTransform>,
              ReadWrite<Velocity>, ReadWrite<Projectile>, Without<Collected>, Maybe<CollisionBox>>
            projectiles,
        Shared<BlockCollision> blocks);
}
