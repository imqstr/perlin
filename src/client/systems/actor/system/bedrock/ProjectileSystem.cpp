#include "client/systems/actor/system/bedrock/ProjectileSystem.hpp"

#include "client/systems/actor/system/shared/ProjectileFlight.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <algorithm>

namespace perlin::entity {
    namespace {
        std::optional<double> sweep(const BlockCollision& blocks, const glm::dvec3& from,
                                    const glm::dvec3& delta) {
            return blocks.terrain.query ? blocks.terrain.Trace(from, delta)
                                        : sweepBlocks(blocks, from, delta);
        }

        bool inWater(const glm::dvec3& pos, const CollisionBox* box, const Projectile& projectile,
                     const motion::Terrain& terrain) {
            const auto& profile = projectile.profile;
            const double height = box && box->boxHeight > 0 ? std::min(box->boxHeight, 4.f) : profile.height;
            return terrain.query && profile.airDrag != profile.liquidDrag &&
                   terrain.InWater(pos, projectileHalfWidth(box, projectile), height);
        }
    }

    void flyBedrockProjectiles(
        Query<ReadWrite<ProjectileView>, ReadWrite<Transform>, ReadWrite<PreviousTransform>,
              ReadWrite<Velocity>, ReadWrite<Projectile>, Without<Collected>, Maybe<CollisionBox>>
            projectiles,
        Shared<BlockCollision> blocks) {
        for (const auto [actor, view, transform, previous, velocity, projectile] : projectiles.each()) {
            const auto* box = projectiles.find<CollisionBox>(actor);
            if (!predicted(velocity, projectile)) {
                continue;
            }
            const bool resting = ageProjectile(view, projectile);
            const auto correction = projectile.correction * 0.5;
            const bool corrects = glm::dot(correction, correction) > 1e-10;
            if (resting && !corrects) {
                continue;
            }
            const auto corrected = transform.pos + correction;
            const glm::dvec3 next(glm::vec3(corrected) + glm::vec3(velocity.vel));
            const double half = projectileHalfWidth(box, projectile);
            if (!blocks->terrain.Ready(transform.pos, corrected, half) ||
                (!resting && !blocks->terrain.Ready(corrected, next, half))) {
                // Hold at the last safe position until the terrain or a new sample arrives.
                if (projectile.ticksSinceServer == 1) {
                    transform.pos = previous.prevPos = projectile.lastServer;
                }
                projectile.correction = glm::dvec3(0.0);
                continue;
            }
            if (!corrects) {
                projectile.correction = glm::dvec3(0.0);
            } else if (moveProjectile(view, transform, projectile, correction,
                                      sweep(*blocks, transform.pos, correction))) {
                projectile.correction -= correction;
            } else {
                continue;
            }
            if (resting) {
                continue;
            }
            const bool water = inWater(transform.pos, box, projectile, blocks->terrain);
            if (water) {
                noteWater(projectile);
            }
            const auto delta = next - transform.pos;
            if (const auto contact = sweep(*blocks, transform.pos, delta)) {
                moveProjectile(view, transform, projectile, delta, contact);
                continue;
            }
            turnTowardsVelocity(view, velocity);
            transform.pos = next;
            velocity.vel = motion::AdvanceVelocity(velocity.vel, projectile.profile, water, false);
        }
    }
}
