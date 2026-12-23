#include "client/systems/model/system/ProjectileSystem.hpp"

#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Projectile.hpp"
#include "util/Angles.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace perlin::entity {
    namespace {
        void turnTowardsVelocity(Actor& e) {
            if (e.javaEdition || glm::dot(e.vel, e.vel) == 0) {
                return;
            }
            // Perlin uses negative yaw toward +X and negative pitch upward.
            const glm::vec3 v(e.vel);
            constexpr float toDegrees = 57.295776f;
            const glm::vec2 direction(std::atan2(-v.x, v.z) * toDegrees,
                                      -std::atan2(v.y, std::sqrt(v.x * v.x + v.z * v.z)) * toDegrees);
            // Bedrock also treats an all-zero previous rotation as uninitialised.
            if (!e.flightKnown || e.flightAngles == glm::vec2(0)) {
                e.prevFlightAngles = e.flightAngles = direction;
                e.flightKnown = true;
                return;
            }
            for (int i = 0; i < 2; ++i) {
                e.flightAngles[i] += math::WrapDegrees(direction[i] - e.flightAngles[i]) * 0.2f;
            }
        }

        void step(Actor& e, Projectile& projectile, const BlockCollision& blocks) {
            projectile.ticksSinceServer = std::min(projectile.ticksSinceServer + 1, 1000000);
            projectile.motionAge = std::min(projectile.motionAge + 1, 1000000);
            const bool stopped =
                e.arrowStopped || e.projGrounded || e.projBlocked ||
                std::min(projectile.ticksSinceServer, projectile.motionAge) > motion::kMaxPredictionTicks ||
                (e.javaEdition && glm::dot(e.vel, e.vel) < 1e-10);
            const auto correction = projectile.correction * 0.5;
            if (stopped && glm::dot(correction, correction) <= 1e-10) {
                return;
            }
            const auto& p = projectile.profile;
            const double half = e.boxSent && e.boxWidth > 0 ? std::min(e.boxWidth * 0.5, 2.0) : p.width * 0.5;
            const auto corrected = e.pos + correction;
            const glm::dvec3 next =
                e.javaEdition ? corrected + e.vel : glm::dvec3(glm::vec3(corrected) + glm::vec3(e.vel));
            if (!e.javaEdition && (!blocks.terrain.Ready(e.pos, corrected, half) ||
                                   (!stopped && !blocks.terrain.Ready(corrected, next, half)))) {
                // Hold at the last safe position until the terrain or a new sample arrives.
                if (projectile.ticksSinceServer == 1) {
                    e.pos = e.prevPos = projectile.lastServer;
                }
                projectile.correction = glm::dvec3(0);
                return;
            }
            const auto blocked = [&](const glm::dvec3& at) {
                constexpr double r = 0.001;
                return blocks.hits && blocks.hits(at.x - r, at.y - r, at.z - r, at.x + r, at.y + r, at.z + r);
            };
            const auto sweep = [&](const glm::dvec3& from, const glm::dvec3& delta) -> std::optional<double> {
                if (!e.javaEdition && blocks.terrain.query) {
                    return blocks.terrain.Trace(from, delta);
                }
                if (!blocks.hits) {
                    return std::nullopt;
                }
                constexpr double r = 0.001;
                const auto to = from + delta;
                if (!blocks.hits(std::min(from.x, to.x) - r, std::min(from.y, to.y) - r,
                                 std::min(from.z, to.z) - r, std::max(from.x, to.x) + r,
                                 std::max(from.y, to.y) + r, std::max(from.z, to.z) + r))
                    return std::nullopt;
                const double fraction = motion::SweepFraction(from, delta, blocked);
                if (fraction < 1) {
                    return fraction;
                }
                return std::nullopt;
            };
            if (glm::dot(correction, correction) > 1e-10) {
                if (const auto contact = sweep(e.pos, correction)) {
                    e.pos += correction * *contact;
                    projectile.correction = glm::dvec3(0);
                    e.projBlocked = true;
                    return;
                }
                e.pos += correction;
                projectile.correction -= correction;
            } else {
                projectile.correction = glm::dvec3(0.0);
            }
            if (stopped) {
                return;
            }
            const double height = e.boxSent && e.boxHeight > 0 ? std::min(e.boxHeight, 4.f) : p.height;
            bool water = false;
            if (blocks.terrain.query && p.airDrag != p.liquidDrag) {
                if (e.javaEdition) {
                    const auto cell = glm::ivec3(glm::floor(e.pos));
                    water = blocks.terrain.query(cell.x, cell.y, cell.z).fluid != 0;
                } else {
                    water = blocks.terrain.InWater(e.pos, half, height);
                }
            }
            if (water && projectile.ticksSinceServer <= motion::kMaxPredictionTicks) {
                projectile.waterTicks |= 1u << (projectile.ticksSinceServer - 1);
            }
            if (const auto contact = sweep(e.pos, next - e.pos)) {
                e.pos += (next - e.pos) * *contact;
                e.projBlocked = true; // visual only; the server decides impact, bounce and removal
                projectile.correction = glm::dvec3(0);
                return;
            }
            turnTowardsVelocity(e);
            e.pos = next;
            e.vel = motion::AdvanceVelocity(e.vel, p, water, e.javaEdition);
        }
    }

    bool predicted(const Actor& e, const Projectile& projectile) {
        return projectile.heardFromServer || glm::dot(e.vel, e.vel) > 1e-8;
    }

    void flyProjectiles(entt::registry& world) {
        const auto& blocks = world.ctx().get<BlockCollision>();
        const auto projectiles = world.view<Actor, Projectile>(entt::exclude<Collected>);
        for (const auto [handle, e, projectile] : projectiles.each()) {
            if (predicted(e, projectile)) {
                step(e, projectile, blocks);
            }
        }
    }

    void receiveProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround) {
        const glm::dvec3 jump = pos - e.pos;
        const glm::dvec3 delta = pos - projectile.lastServer;
        const double dist2 = glm::dot(delta, delta);
        const int ticks = projectile.ticksSinceServer;
        const bool comparable = projectile.heardFromServer && ticks > 0 && !projectile.motionFresh;
        if (comparable && !onGround && dist2 > 1e-10 && ticks <= motion::kMaxPredictionTicks) {
            const auto velocity =
                motion::EndVelocity(delta, ticks, projectile.profile, projectile.waterTicks);
            if (glm::dot(velocity, velocity) < 4096.0) {
                e.vel = velocity;
                if (e.arrowShakeTicks == 0) {
                    e.arrowStopped = false;
                }
            }
        }
        const bool arrow = e.type == "minecraft:arrow";
        const bool stopped = comparable && dist2 <= 1e-10 && (arrow || e.type == "minecraft:thrown_trident");
        if (stopped && arrow) {
            e.arrowStopped = true;
        }
        const bool wasBlocked = e.projBlocked;
        projectile.motionFresh = false;
        projectile.heardFromServer = true;
        projectile.lastServer = pos;
        projectile.ticksSinceServer = 0;
        projectile.waterTicks = 0;
        e.projBlocked = false;
        e.projGrounded = onGround || stopped;
        if (e.projGrounded || e.arrowStopped) {
            e.vel = glm::dvec3(0.0);
        }
        // A large correction or an impact is final. A small one is eased in while it keeps flying.
        if (e.projGrounded || e.arrowStopped || wasBlocked || glm::dot(jump, jump) > 4.0) {
            e.pos = pos;
            if (glm::dot(jump, jump) > 144.0) {
                e.prevPos = pos;
            }
            projectile.correction = glm::dvec3(0.0);
        } else {
            projectile.correction = jump;
        }
        e.lerp.steps = 0;
        e.hasQueued = false;
    }

    void placeProjectile(Actor& e, Projectile& projectile, const glm::dvec3& pos, bool onGround,
                         bool restart) {
        projectile = {.profile = projectile.profile,
                      .heardFromServer = true,
                      .lastServer = pos,
                      .motionAge = projectile.motionAge};
        e.projBlocked = false;
        e.projGrounded = onGround;
        if (!restart) {
            return;
        }
        e.flightKnown = false;
        e.arrowStopped = onGround;
        e.arrowShakeTicks = 0;
        if (onGround) {
            e.vel = glm::dvec3(0.0);
        }
    }

    void launchProjectile(Actor& e, Projectile& projectile, bool onGround) {
        const bool moving = glm::dot(e.vel, e.vel) >= 1e-8;
        // A zero spawn vector is not evidence against a subsequent position-only launch.
        projectile.motionFresh = e.javaEdition || moving || projectile.heardFromServer;
        projectile.motionAge = 0;
        if (!projectile.heardFromServer) {
            projectile.heardFromServer = true;
            projectile.lastServer = e.pos;
            projectile.ticksSinceServer = 0;
        }
        e.projGrounded = !moving || onGround;
        if (e.projGrounded) {
            stopProjectile(e, projectile);
        } else {
            e.projBlocked = false;
            if (!e.flightKnown) {
                turnTowardsVelocity(e);
            }
        }
        if (e.type == "minecraft:arrow") {
            e.arrowStopped = e.projGrounded;
            if (!e.arrowStopped) {
                e.arrowShakeTicks = 0;
            }
        }
    }

    void stopProjectile(Actor& e, Projectile& projectile) {
        projectile.correction = glm::dvec3(0.0);
        e.vel = glm::dvec3(0.0);
    }
}
