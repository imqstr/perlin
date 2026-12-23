#pragma once
#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Projectile.hpp"

#include <optional>

namespace perlin::entity {
    bool predicted(const Actor& e, const Projectile& projectile);
    // Counts the tick and returns whether the projectile rests.
    bool ageProjectile(const Actor& e, Projectile& projectile);
    std::optional<double> sweepBlocks(const BlockCollision& blocks, const glm::dvec3& from,
                                      const glm::dvec3& delta);
    double projectileHalfWidth(const Actor& e, const Projectile& projectile);
    void noteWater(Projectile& projectile);
    void turnTowardsVelocity(Actor& e);

    // Moves up to the first contact and returns whether the way was free.
    bool moveProjectile(Actor& e, Projectile& projectile, const glm::dvec3& delta,
                        std::optional<double> contact);

    void receiveProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround);
    void placeProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround,
                         bool restart);
    void launchProjectile(Actor& e, Projectile& projectile, bool onGround);
    void stopProjectile(Actor& e, Projectile& projectile);
}
