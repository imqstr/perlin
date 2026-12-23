#pragma once
#include <entt/entity/registry.hpp>
#include <glm/glm.hpp>

namespace perlin::entity {
    struct Actor;
    struct Projectile;

    bool predicted(const Actor& e, const Projectile& projectile);
    void flyProjectiles(entt::registry& world);
    void receiveProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround);
    void placeProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround,
                         bool restart);
    void launchProjectile(Actor& e, Projectile& projectile, bool onGround);
    void stopProjectile(Actor& e, Projectile& projectile);
}
