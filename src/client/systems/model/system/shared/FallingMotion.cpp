#include "client/systems/model/system/shared/FallingMotion.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    namespace {
        double fallingHeight(const CollisionBox* box) {
            return box && box->boxHeight > 0 ? std::clamp(static_cast<double>(box->boxHeight), 0.01, 4.0)
                                             : 0.98;
        }

        // How much of the way is free, from 0 to 1.
        double sweep(const CollisionBox* box, const BlockCollision& blocks, const glm::dvec3& from,
                     const glm::dvec3& delta) {
            const double half = fallingHalfWidth(box), height = fallingHeight(box);
            const auto to = from + delta;
            if (!blocks.hits(std::min(from.x, to.x) - half, std::min(from.y, to.y),
                             std::min(from.z, to.z) - half, std::max(from.x, to.x) + half,
                             std::max(from.y, to.y) + height, std::max(from.z, to.z) + half)) {
                return 1.0;
            }
            return motion::SweepFraction(from, delta, [&](const glm::dvec3& p) {
                return blocks.hits(p.x - half, p.y, p.z - half, p.x + half, p.y + height, p.z + half);
            });
        }
    }

    double fallingHalfWidth(const CollisionBox* box) {
        return box && box->boxWidth > 0 ? std::clamp(box->boxWidth * 0.5, 0.01, 2.0) : 0.49;
    }

    void holdAtServer(Transform& transform, PreviousTransform& previous, Falling& falling,
                      const BlockCollision& blocks) {
        // Missing support is indistinguishable from air while a column streams.
        if (falling.heardFromServer && (!blocks.hits || falling.ticksSinceServer == 1)) {
            transform.pos = previous.prevPos = falling.lastServer;
        }
        falling.correction = glm::dvec3(0.0);
    }

    glm::dvec3 pullToServer(glm::dvec3 pos, const CollisionBox* box, Falling& falling,
                            const BlockCollision& blocks) {
        const glm::dvec3 pull = falling.correction * 0.5;
        if (glm::dot(pull, pull) <= 1e-10) {
            falling.correction = glm::dvec3(0.0);
            return pos;
        }
        // Axis by axis, so a blocked height does not stop the horizontal position from catching up.
        for (const int axis : {1, 0, 2}) {
            glm::dvec3 delta(0.0);
            delta[axis] = pull[axis];
            if (std::abs(delta[axis]) < 1e-12) {
                continue;
            }
            const double free = sweep(box, blocks, pos, delta);
            pos += delta * free;
            if (free < 1.0) {
                falling.correction[axis] = 0.0;
            } else {
                falling.correction[axis] -= delta[axis];
            }
        }
        return pos;
    }

    bool moveThroughBlocks(glm::dvec3& pos, Velocity& velocity, const CollisionBox* box, Falling& falling,
                           const BlockCollision& blocks) {
        bool grounded = falling.serverGrounded;
        for (const int axis : {1, 0, 2}) {
            if (std::abs(velocity.vel[axis]) < 1e-12) {
                continue;
            }
            glm::dvec3 delta(0.0);
            delta[axis] = velocity.vel[axis];
            const double free = sweep(box, blocks, pos, delta);
            pos += delta * free;
            if (free >= 1.0) {
                continue;
            }
            if (axis == 1 && velocity.vel.y < 0) {
                grounded = true;
                falling.correction.y = std::max(0.0, falling.correction.y);
            }
            velocity.vel[axis] = 0.0;
        }
        return grounded;
    }

    void settle(Transform& transform, MoveSerial& moves, const glm::dvec3& pos) {
        if (glm::dot(pos - transform.pos, pos - transform.pos) > 1e-12) {
            transform.pos = pos;
            ++moves.moveSerial;
        }
    }

    bool liftOutOfBlocks(Transform& transform, PreviousTransform& previous, Velocity& velocity,
                         const CollisionBox* box, Falling& falling, const BlockCollision& blocks) {
        if (!blocks.hits || !falling.tnt) {
            return true;
        }
        const double half = fallingHalfWidth(box), height = fallingHeight(box);
        const auto blocked = [&](const glm::dvec3& p) {
            return blocks.hits(p.x - half, p.y, p.z - half, p.x + half, p.y + height, p.z + half);
        };
        glm::dvec3 pos = transform.pos;
        if (!motion::ResolveSupportOverlap(pos, blocked)) {
            return false;
        }
        if (pos.y == transform.pos.y) {
            return true;
        }
        transform.pos = previous.prevPos = pos;
        velocity.vel.y = std::max(0.0, velocity.vel.y);
        falling.correction.y = std::max(0.0, falling.correction.y);
        return true;
    }

    void receiveFalling(Transform& transform, PreviousTransform& previous, Velocity& velocity,
                        Falling& falling, const glm::dvec3& pos, bool onGround) {
        const glm::dvec3 miss = pos - transform.pos;
        const int ticks = falling.ticksSinceServer;
        if (falling.heardFromServer && ticks > 0 && !falling.motionFresh && !onGround &&
            ticks <= motion::kMaxPredictionTicks && glm::dot(miss, miss) > 1.0) {
            const auto displacement = pos - falling.lastServer;
            glm::dvec3 v;
            if (falling.gravityFirst) {
                // TNT moves after gravity, so the next displacement already includes it.
                v = motion::EndVelocity(displacement, ticks, {tntGravity, tntDrag, tntDrag}, 0);
                v.y += tntGravity;
            } else {
                v = displacement / static_cast<double>(ticks);
                v.y -= 0.04 * ticks * 0.5;
            }
            if (glm::dot(v, v) < 100.0) {
                velocity.vel = v;
            }
        }
        falling.heardFromServer = true;
        falling.lastServer = pos;
        falling.ticksSinceServer = 0;
        falling.motionFresh = false;
        falling.serverGrounded = onGround;
        if (onGround) {
            // Never ease the height through the block it landed on.
            transform.pos.y = previous.prevPos.y = pos.y;
            velocity.vel.y = 0.0;
        }
        if (glm::dot(miss, miss) > 4.0 || (onGround && falling.gravityFirst)) {
            transform.pos = previous.prevPos = pos;
            falling.correction = glm::dvec3(0.0);
        } else {
            falling.correction = pos - transform.pos;
        }
    }

    void placeFalling(Velocity& velocity, Falling& falling, const glm::dvec3& pos, bool onGround) {
        falling = {.tnt = falling.tnt,
                   .gravityFirst = falling.gravityFirst,
                   .heardFromServer = true,
                   .serverGrounded = onGround,
                   .lastServer = pos};
        if (onGround) {
            velocity.vel.y = 0.0;
        }
    }
}
