#pragma once
#include "client/systems/actor/component/shared/BlockCollision.hpp"
#include "client/systems/actor/component/shared/CollisionBox.hpp"
#include "client/systems/actor/component/shared/PreviousTransform.hpp"
#include "client/systems/actor/component/shared/Projectile.hpp"
#include "client/systems/actor/component/shared/ProjectileView.hpp"
#include "client/systems/actor/component/shared/Transform.hpp"
#include "client/systems/actor/component/shared/Velocity.hpp"

#include <optional>

namespace perlin::entity {
    bool predicted(const Velocity& velocity, const Projectile& projectile);
    // Counts the tick and returns whether the projectile rests.
    bool ageProjectile(const ProjectileView& view, Projectile& projectile);
    std::optional<double> sweepBlocks(const BlockCollision& blocks, const glm::dvec3& from,
                                      const glm::dvec3& delta);
    double projectileHalfWidth(const CollisionBox* box, const Projectile& projectile);
    void noteWater(Projectile& projectile);
    void turnTowardsVelocity(ProjectileView& view, const Velocity& velocity);

    // Moves up to the first contact and returns whether the way was free.
    bool moveProjectile(ProjectileView& view, Transform& transform, Projectile& projectile,
                        const glm::dvec3& delta, std::optional<double> contact);

    void receiveProjectile(ProjectileView& view, Transform& transform, PreviousTransform& previous,
                           Velocity& velocity, Projectile& projectile, const glm::dvec3& pos, bool onGround);
    void placeProjectile(ProjectileView& view, Velocity& velocity, Projectile& projectile,
                         const glm::dvec3& pos, bool onGround, bool restart);
    void launchProjectile(ProjectileView& view, const glm::dvec3& pos, Velocity& velocity,
                          Projectile& projectile, bool onGround, bool java);
    void stopProjectile(Velocity& velocity, Projectile& projectile);
}
