#include "client/systems/model/system/JavaProjectileSystem.hpp"

#include "client/systems/model/system/ProjectileFlight.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::entity {
    namespace {
        bool inWater(const Actor& e, const Projectile& projectile, const motion::Terrain& terrain) {
            if (!terrain.query || projectile.profile.airDrag == projectile.profile.liquidDrag) {
                return false;
            }
            const auto cell = glm::ivec3(glm::floor(e.pos));
            return terrain.query(cell.x, cell.y, cell.z).fluid != 0;
        }
    }

    void flyJavaProjectiles(Query<ReadWrite<Actor>, ReadWrite<Projectile>, Without<Collected>> projectiles,
                            Shared<BlockCollision> blocks) {
        for (const auto [handle, e, projectile] : projectiles.each()) {
            if (!predicted(e, projectile)) {
                continue;
            }
            const bool resting = ageProjectile(e, projectile) || glm::dot(e.vel, e.vel) < 1e-10;
            const auto correction = projectile.correction * 0.5;
            const bool corrects = glm::dot(correction, correction) > 1e-10;
            if (resting && !corrects) {
                continue;
            }
            const glm::dvec3 next = e.pos + correction + e.vel;
            if (!corrects) {
                projectile.correction = glm::dvec3(0.0);
            } else if (moveProjectile(e, projectile, correction, sweepBlocks(*blocks, e.pos, correction))) {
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
            if (const auto contact = sweepBlocks(*blocks, e.pos, delta)) {
                moveProjectile(e, projectile, delta, contact);
                continue;
            }
            e.pos = next;
            e.vel = motion::AdvanceVelocity(e.vel, projectile.profile, water, true);
        }
    }
}
