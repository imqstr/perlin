#include "client/systems/model/system/BedrockProjectileSystem.hpp"

#include "client/systems/model/system/ProjectileFlight.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <algorithm>

namespace perlin::entity {
    namespace {
        std::optional<double> sweep(const BlockCollision& blocks, const glm::dvec3& from,
                                    const glm::dvec3& delta) {
            return blocks.terrain.query ? blocks.terrain.Trace(from, delta)
                                        : sweepBlocks(blocks, from, delta);
        }

        bool inWater(const Actor& e, const Projectile& projectile, const motion::Terrain& terrain) {
            const auto& profile = projectile.profile;
            const double height = e.boxSent && e.boxHeight > 0 ? std::min(e.boxHeight, 4.f) : profile.height;
            return terrain.query && profile.airDrag != profile.liquidDrag &&
                   terrain.InWater(e.pos, projectileHalfWidth(e, projectile), height);
        }
    }

    void flyBedrockProjectiles(Query<ReadWrite<Actor>, ReadWrite<Projectile>, Without<Collected>> projectiles,
                               Shared<BlockCollision> blocks) {
        for (const auto [handle, e, projectile] : projectiles.each()) {
            if (!predicted(e, projectile)) {
                continue;
            }
            const bool resting = ageProjectile(e, projectile);
            const auto correction = projectile.correction * 0.5;
            const bool corrects = glm::dot(correction, correction) > 1e-10;
            if (resting && !corrects) {
                continue;
            }
            const auto corrected = e.pos + correction;
            const glm::dvec3 next(glm::vec3(corrected) + glm::vec3(e.vel));
            const double half = projectileHalfWidth(e, projectile);
            if (!blocks->terrain.Ready(e.pos, corrected, half) ||
                (!resting && !blocks->terrain.Ready(corrected, next, half))) {
                // Hold at the last safe position until the terrain or a new sample arrives.
                if (projectile.ticksSinceServer == 1) {
                    e.pos = e.prevPos = projectile.lastServer;
                }
                projectile.correction = glm::dvec3(0.0);
                continue;
            }
            if (!corrects) {
                projectile.correction = glm::dvec3(0.0);
            } else if (moveProjectile(e, projectile, correction, sweep(*blocks, e.pos, correction))) {
                projectile.correction -= correction;
            } else {
                continue;
            }
            if (resting) {
                continue;
            }
            const bool water = inWater(e, projectile, blocks->terrain);
            if (water) {
                noteWater(projectile);
            }
            const auto delta = next - e.pos;
            if (const auto contact = sweep(*blocks, e.pos, delta)) {
                moveProjectile(e, projectile, delta, contact);
                continue;
            }
            turnTowardsVelocity(e);
            e.pos = next;
            e.vel = motion::AdvanceVelocity(e.vel, projectile.profile, water, false);
        }
    }
}
