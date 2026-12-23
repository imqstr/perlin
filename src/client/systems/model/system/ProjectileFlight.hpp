#pragma once
#include "client/systems/model/EntityTracker.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Projectile.hpp"

#include <optional>

namespace perlin::entity {
    bool predicted(const Velocity& velocity, const Projectile& projectile);
    // Counts the tick and returns whether the projectile rests.
    bool ageProjectile(const Actor& e, Projectile& projectile);
    std::optional<double> sweepBlocks(const BlockCollision& blocks, const glm::dvec3& from,
                                      const glm::dvec3& delta);
    double projectileHalfWidth(const CollisionBox* box, const Projectile& projectile);
    void noteWater(Projectile& projectile);
    void turnTowardsVelocity(Actor& e, const Velocity& velocity);

    // Moves up to the first contact and returns whether the way was free.
    bool moveProjectile(Actor& e, Transform& transform, Projectile& projectile, const glm::dvec3& delta,
                        std::optional<double> contact);

    void receiveProjectile(Actor& e, Transform& transform, PreviousTransform& previous, Velocity& velocity,
                           Projectile& projectile, const glm::dvec3& pos, bool onGround);
    void placeProjectile(Actor& e, Velocity& velocity, Projectile& projectile, const glm::dvec3& pos,
                         bool onGround, bool restart);
    void launchProjectile(Actor& e, const glm::dvec3& pos, Velocity& velocity, Projectile& projectile,
                          bool onGround, bool java);
    void stopProjectile(Velocity& velocity, Projectile& projectile);
}
