#include "client/systems/model/system/FallingSystem.hpp"

#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/Falling.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    namespace {
        constexpr float tntGravity = 0.04f, tntDrag = 0.98f;

        double halfWidth(const Actor& e) {
            return e.boxSent && e.boxWidth > 0 ? std::clamp(e.boxWidth * 0.5, 0.01, 2.0) : 0.49;
        }

        double boxHeight(const Actor& e) {
            return e.boxSent && e.boxHeight > 0 ? std::clamp(static_cast<double>(e.boxHeight), 0.01, 4.0)
                                                : 0.98;
        }

        void step(Actor& e, Falling& falling, const BlockCollision& blocks) {
            falling.ticksSinceServer = std::min(falling.ticksSinceServer + 1, 1000000);
            const bool tnt = falling.tnt;
            const double half = halfWidth(e), height = boxHeight(e);
            const auto corrected = e.pos + falling.correction * 0.5;
            if (!blocks.hits ||
                (!e.javaEdition && (!blocks.terrain.Ready(e.pos, corrected, half) ||
                                    !blocks.terrain.Ready(corrected, corrected + e.vel, half)))) {
                // Missing support is indistinguishable from air while a column streams.
                if (falling.heardFromServer && (!blocks.hits || falling.ticksSinceServer == 1)) {
                    e.pos = e.prevPos = falling.lastServer;
                }
                falling.correction = glm::dvec3(0.0);
                return;
            }
            const auto blocked = [&](const glm::dvec3& p) {
                return blocks.hits &&
                       blocks.hits(p.x - half, p.y, p.z - half, p.x + half, p.y + height, p.z + half);
            };
            const auto sweep = [&](const glm::dvec3& from, const glm::dvec3& delta) {
                if (!blocks.hits) {
                    return 1.0;
                }
                const auto to = from + delta;
                if (!blocks.hits(std::min(from.x, to.x) - half, std::min(from.y, to.y),
                                 std::min(from.z, to.z) - half, std::max(from.x, to.x) + half,
                                 std::max(from.y, to.y) + height, std::max(from.z, to.z) + half))
                    return 1.0;
                return motion::SweepFraction(from, delta, blocked);
            };
            // Repair shallow support overlap before stepping; if the world is not
            // loaded or the actor is fully obstructed, wait for the next sample.
            if (tnt && (!e.javaEdition || e.vel.y <= 0.0) && !liftOutOfBlocks(e, falling, blocks)) {
                return;
            }
            glm::dvec3 p = e.pos;
            const glm::dvec3 pull = falling.correction * 0.5;
            if (glm::dot(pull, pull) > 1e-10) {
                // Reconcile axis by axis so a blocked vertical correction does not
                // prevent the horizontal position from catching up.
                for (int axis : {1, 0, 2}) {
                    glm::dvec3 delta(0.0);
                    delta[axis] = pull[axis];
                    if (std::abs(delta[axis]) < 1e-12) {
                        continue;
                    }
                    const double f = sweep(p, delta);
                    p += delta * f;
                    if (f < 1.0) {
                        falling.correction[axis] = 0.0;
                    } else {
                        falling.correction[axis] -= delta[axis];
                    }
                }
            } else {
                falling.correction = glm::dvec3(0.0);
            }
            if (falling.serverGrounded) {
                e.vel.y = 0.0;
            } else if (tnt) {
                e.vel.y = e.javaEdition ? e.vel.y - 0.04 : static_cast<float>(e.vel.y) - tntGravity;
            } else {
                e.vel.y = (e.vel.y - 0.04) * 0.98;
            }
            bool grounded = falling.serverGrounded;
            const auto moveAxis = [&](int axis) {
                if (std::abs(e.vel[axis]) < 1e-12) {
                    return;
                }
                glm::dvec3 delta(0.0);
                delta[axis] = e.vel[axis];
                const double f = sweep(p, delta);
                p += delta * f;
                if (f < 1.0) {
                    if (axis == 1 && e.vel.y < 0) {
                        grounded = true;
                        if (falling.correction.y < 0.0) {
                            falling.correction.y = 0.0;
                        }
                    }
                    e.vel[axis] = 0.0;
                }
            };
            moveAxis(1);
            moveAxis(0);
            moveAxis(2);
            if (tnt && !e.javaEdition) {
                glm::vec3 velocity = glm::vec3(e.vel) * tntDrag;
                if (grounded) {
                    velocity *= glm::vec3(0.7f, -0.5f, 0.7f);
                }
                e.vel = velocity;
            } else if (tnt) {
                e.vel *= 0.98;
                if (grounded) {
                    e.vel.x *= 0.7;
                    e.vel.z *= 0.7;
                }
            }
            if (glm::dot(p - e.pos, p - e.pos) > 1e-12) {
                e.pos = p;
                e.moveSerial++;
            }
            e.onGround = grounded;
        }
    }

    void fall(entt::registry& world) {
        const auto& blocks = world.ctx().get<BlockCollision>();
        for (const auto [handle, e, falling] : world.view<Actor, Falling>(entt::exclude<Collected>).each()) {
            step(e, falling, blocks);
        }
    }

    bool liftOutOfBlocks(Actor& e, Falling& falling, const BlockCollision& blocks) {
        if (!blocks.hits || !falling.tnt) {
            return true;
        }
        const double half = halfWidth(e), height = boxHeight(e);
        if (!e.javaEdition && !blocks.terrain.Ready(e.pos, e.pos, half)) {
            return false;
        }
        const auto blocked = [&](const glm::dvec3& p) {
            return blocks.hits(p.x - half, p.y, p.z - half, p.x + half, p.y + height, p.z + half);
        };
        glm::dvec3 pos = e.pos;
        if (!motion::ResolveSupportOverlap(pos, blocked)) {
            return false;
        }
        if (pos.y == e.pos.y) {
            return true;
        }
        e.pos = e.prevPos = pos;
        e.vel.y = std::max(0.0, e.vel.y);
        falling.correction.y = std::max(0.0, falling.correction.y);
        return true;
    }

    void receiveFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround) {
        const glm::dvec3 miss = pos - e.pos;
        const int ticks = falling.ticksSinceServer;
        if (falling.heardFromServer && ticks > 0 && !falling.motionFresh && !onGround &&
            ticks <= motion::kMaxPredictionTicks && glm::dot(miss, miss) > 1.0) {
            const auto displacement = pos - falling.lastServer;
            glm::dvec3 v;
            if (!e.javaEdition && falling.tnt) {
                // TNT moves after gravity, so the next displacement already includes it.
                v = motion::EndVelocity(displacement, ticks, {tntGravity, tntDrag, tntDrag}, 0);
                v.y += tntGravity;
            } else {
                v = displacement / static_cast<double>(ticks);
                v.y -= 0.04 * ticks * 0.5;
            }
            if (glm::dot(v, v) < 100.0) {
                e.vel = v;
            }
        }
        falling.heardFromServer = true;
        falling.lastServer = pos;
        falling.ticksSinceServer = 0;
        falling.motionFresh = false;
        falling.serverGrounded = onGround;
        if (onGround) {
            // Never ease the height through the block it landed on.
            e.pos.y = e.prevPos.y = pos.y;
            e.vel.y = 0.0;
        }
        if (glm::dot(miss, miss) > 4.0 || (onGround && !e.javaEdition && falling.tnt)) {
            e.pos = e.prevPos = pos;
            falling.correction = glm::dvec3(0.0);
        } else {
            falling.correction = pos - e.pos;
        }
        e.lerp.steps = 0;
        e.hasQueued = false;
    }

    void placeFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround) {
        falling = {
            .tnt = falling.tnt, .heardFromServer = true, .serverGrounded = onGround, .lastServer = pos};
        if (onGround) {
            e.vel.y = 0.0;
        }
    }
}
