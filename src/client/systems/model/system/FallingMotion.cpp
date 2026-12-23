#include "client/systems/model/system/FallingMotion.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::entity {
    namespace {
        double boxHeight(const Actor& e) {
            return e.boxSent && e.boxHeight > 0 ? std::clamp(static_cast<double>(e.boxHeight), 0.01, 4.0)
                                                : 0.98;
        }

        // How much of the way is free, from 0 to 1.
        double sweep(const Actor& e, const BlockCollision& blocks, const glm::dvec3& from,
                     const glm::dvec3& delta) {
            const double half = fallingHalfWidth(e), height = boxHeight(e);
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

    double fallingHalfWidth(const Actor& e) {
        return e.boxSent && e.boxWidth > 0 ? std::clamp(e.boxWidth * 0.5, 0.01, 2.0) : 0.49;
    }

    void holdAtServer(Actor& e, Falling& falling, const BlockCollision& blocks) {
        // Missing support is indistinguishable from air while a column streams.
        if (falling.heardFromServer && (!blocks.hits || falling.ticksSinceServer == 1)) {
            e.pos = e.prevPos = falling.lastServer;
        }
        falling.correction = glm::dvec3(0.0);
    }

    glm::dvec3 pullToServer(const Actor& e, Falling& falling, const BlockCollision& blocks) {
        glm::dvec3 pos = e.pos;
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
            const double free = sweep(e, blocks, pos, delta);
            pos += delta * free;
            if (free < 1.0) {
                falling.correction[axis] = 0.0;
            } else {
                falling.correction[axis] -= delta[axis];
            }
        }
        return pos;
    }

    bool moveThroughBlocks(Actor& e, Falling& falling, const BlockCollision& blocks, glm::dvec3& pos) {
        bool grounded = falling.serverGrounded;
        for (const int axis : {1, 0, 2}) {
            if (std::abs(e.vel[axis]) < 1e-12) {
                continue;
            }
            glm::dvec3 delta(0.0);
            delta[axis] = e.vel[axis];
            const double free = sweep(e, blocks, pos, delta);
            pos += delta * free;
            if (free >= 1.0) {
                continue;
            }
            if (axis == 1 && e.vel.y < 0) {
                grounded = true;
                falling.correction.y = std::max(0.0, falling.correction.y);
            }
            e.vel[axis] = 0.0;
        }
        return grounded;
    }

    void settle(Actor& e, const glm::dvec3& pos, bool grounded) {
        if (glm::dot(pos - e.pos, pos - e.pos) > 1e-12) {
            e.pos = pos;
            e.moveSerial++;
        }
        e.onGround = grounded;
    }

    bool liftOutOfBlocks(Actor& e, Falling& falling, const BlockCollision& blocks) {
        if (!blocks.hits || !falling.tnt) {
            return true;
        }
        const double half = fallingHalfWidth(e), height = boxHeight(e);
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
    }

    void placeFalling(Actor& e, Falling& falling, const glm::dvec3& pos, bool onGround) {
        falling = {
            .tnt = falling.tnt, .heardFromServer = true, .serverGrounded = onGround, .lastServer = pos};
        if (onGround) {
            e.vel.y = 0.0;
        }
    }
}
