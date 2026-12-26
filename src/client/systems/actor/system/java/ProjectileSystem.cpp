#include "client/systems/actor/system/java/ProjectileSystem.hpp"

#include "client/systems/actor/system/shared/ProjectileFlight.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::entity {
    namespace {
        bool inWater(const glm::dvec3& pos, const Projectile& projectile, const motion::Terrain& terrain) {
            if (!terrain.query || projectile.profile.airDrag == projectile.profile.liquidDrag) {
                return false;
            }
            const auto cell = glm::ivec3(glm::floor(pos));
            return terrain.query(cell.x, cell.y, cell.z).fluid == 1;
        }
    }

    void flyJavaProjectiles(Query<ReadWrite<ProjectileView>, ReadWrite<Transform>, ReadWrite<Velocity>,
                                  ReadWrite<Projectile>, Without<Collected>>
                                projectiles,
                            Shared<BlockCollision> blocks) {
        for (const auto [actor, view, transform, velocity, projectile] : projectiles.each()) {
            if (!predicted(velocity, projectile)) {
                continue;
            }
            const bool resting =
                ageProjectile(view, projectile) || glm::dot(velocity.vel, velocity.vel) < 1e-10;
            const auto correction = projectile.correction * 0.5;
            const bool corrects = glm::dot(correction, correction) > 1e-10;
            if (resting && !corrects) {
                continue;
            }
            const glm::dvec3 next = transform.pos + correction + velocity.vel;
            if (!corrects) {
                projectile.correction = glm::dvec3(0.0);
            } else if (moveProjectile(view, transform, projectile, correction,
                                      sweepBlocks(*blocks, transform.pos, correction))) {
                projectile.correction -= correction;
            } else {
                continue;
            }
            if (resting) {
                continue;
            }
            const bool water = inWater(transform.pos, projectile, blocks->terrain);
            if (water) {
                noteWater(projectile);
            }
            const auto delta = next - transform.pos;
            if (const auto contact = sweepBlocks(*blocks, transform.pos, delta)) {
                moveProjectile(view, transform, projectile, delta, contact);
                continue;
            }
            transform.pos = next;
            velocity.vel = motion::AdvanceVelocity(velocity.vel, projectile.profile, water, true);
        }
    }
}
