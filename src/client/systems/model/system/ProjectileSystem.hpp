#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "util/Ecs.hpp"

namespace perlin::entity {
    using namespace ecs;

    void flyProjectiles(Query<ReadWrite<Actor>, ReadWrite<Projectile>, Without<Collected>> projectiles,
                        Shared<BlockCollision> blocks);
    bool predicted(const Actor& e, const Projectile& projectile);
    void receiveProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround);
    void placeProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround,
                         bool restart);
    void launchProjectile(Actor& e, Projectile& projectile, bool onGround);
    void stopProjectile(Actor& e, Projectile& projectile);
}
