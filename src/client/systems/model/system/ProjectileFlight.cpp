#include "client/systems/model/system/ProjectileFlight.hpp"

#include "util/Angles.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    bool predicted(const Velocity& velocity, const Projectile& projectile) {
        return projectile.heardFromServer || glm::dot(velocity.vel, velocity.vel) > 1e-8;
    }

    bool ageProjectile(const Actor& e, Projectile& projectile) {
        projectile.ticksSinceServer = std::min(projectile.ticksSinceServer + 1, 1000000);
        projectile.motionAge = std::min(projectile.motionAge + 1, 1000000);
        return e.arrowStopped || e.projGrounded || e.projBlocked ||
               std::min(projectile.ticksSinceServer, projectile.motionAge) > motion::kMaxPredictionTicks;
    }

    std::optional<double> sweepBlocks(const BlockCollision& blocks, const glm::dvec3& from,
                                      const glm::dvec3& delta) {
        if (!blocks.hits) {
            return std::nullopt;
        }
        constexpr double r = 0.001;
        const auto to = from + delta;
        if (!blocks.hits(std::min(from.x, to.x) - r, std::min(from.y, to.y) - r, std::min(from.z, to.z) - r,
                         std::max(from.x, to.x) + r, std::max(from.y, to.y) + r,
                         std::max(from.z, to.z) + r)) {
            return std::nullopt;
        }
        const double fraction = motion::SweepFraction(from, delta, [&](const glm::dvec3& at) {
            return blocks.hits(at.x - r, at.y - r, at.z - r, at.x + r, at.y + r, at.z + r);
        });
        return fraction < 1 ? std::optional(fraction) : std::nullopt;
    }

    double projectileHalfWidth(const CollisionBox* box, const Projectile& projectile) {
        return box && box->boxWidth > 0 ? std::min(box->boxWidth * 0.5, 2.0) : projectile.profile.width * 0.5;
    }

    void noteWater(Projectile& projectile) {
        if (projectile.ticksSinceServer <= motion::kMaxPredictionTicks) {
            projectile.waterTicks |= 1u << (projectile.ticksSinceServer - 1);
        }
    }

    void turnTowardsVelocity(Actor& e, const Velocity& velocity) {
        if (glm::dot(velocity.vel, velocity.vel) == 0) {
            return;
        }
        // Perlin uses negative yaw toward +X and negative pitch upward.
        const glm::vec3 v(velocity.vel);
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

    bool moveProjectile(Actor& e, Transform& transform, Projectile& projectile, const glm::dvec3& delta,
                        std::optional<double> contact) {
        if (!contact) {
            transform.pos += delta;
            return true;
        }
        // The server decides impact, bounce and removal.
        transform.pos += delta * *contact;
        e.projBlocked = true;
        projectile.correction = glm::dvec3(0.0);
        return false;
    }

    void receiveProjectile(Actor& e, Transform& transform, PreviousTransform& previous, Velocity& velocity,
                           Projectile& projectile, const glm::dvec3& pos, bool onGround) {
        const glm::dvec3 jump = pos - transform.pos;
        const glm::dvec3 delta = pos - projectile.lastServer;
        const double dist2 = glm::dot(delta, delta);
        const int ticks = projectile.ticksSinceServer;
        const bool comparable = projectile.heardFromServer && ticks > 0 && !projectile.motionFresh;
        if (comparable && !onGround && dist2 > 1e-10 && ticks <= motion::kMaxPredictionTicks) {
            const auto end = motion::EndVelocity(delta, ticks, projectile.profile, projectile.waterTicks);
            if (glm::dot(end, end) < 4096.0) {
                velocity.vel = end;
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
            velocity.vel = glm::dvec3(0.0);
        }
        // A large correction or an impact is final. A small one is eased in while it keeps flying.
        if (e.projGrounded || e.arrowStopped || wasBlocked || glm::dot(jump, jump) > 4.0) {
            transform.pos = pos;
            if (glm::dot(jump, jump) > 144.0) {
                previous.prevPos = pos;
            }
            projectile.correction = glm::dvec3(0.0);
        } else {
            projectile.correction = jump;
        }
    }

    void placeProjectile(Actor& e, Velocity& velocity, Projectile& projectile, const glm::dvec3& pos,
                         bool onGround, bool restart) {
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
            velocity.vel = glm::dvec3(0.0);
        }
    }

    void launchProjectile(Actor& e, const glm::dvec3& pos, Velocity& velocity, Projectile& projectile,
                          bool onGround, bool java) {
        const bool moving = glm::dot(velocity.vel, velocity.vel) >= 1e-8;
        // A zero spawn vector is not evidence against a subsequent position-only launch.
        projectile.motionFresh = java || moving || projectile.heardFromServer;
        projectile.motionAge = 0;
        if (!projectile.heardFromServer) {
            projectile.heardFromServer = true;
            projectile.lastServer = pos;
            projectile.ticksSinceServer = 0;
        }
        e.projGrounded = !moving || onGround;
        if (e.projGrounded) {
            stopProjectile(velocity, projectile);
        } else {
            e.projBlocked = false;
            if (!java && !e.flightKnown) {
                turnTowardsVelocity(e, velocity);
            }
        }
        if (e.type == "minecraft:arrow") {
            e.arrowStopped = e.projGrounded;
            if (!e.arrowStopped) {
                e.arrowShakeTicks = 0;
            }
        }
    }

    void stopProjectile(Velocity& velocity, Projectile& projectile) {
        projectile.correction = glm::dvec3(0.0);
        velocity.vel = glm::dvec3(0.0);
    }
}
