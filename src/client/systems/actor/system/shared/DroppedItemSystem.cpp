#include "client/systems/actor/system/shared/DroppedItemSystem.hpp"

#include "util/SimClock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace perlin::entity {
    namespace {
        // Returns whether the item lies on a block.
        bool step(Transform& transform, Velocity& velocity, MoveSerial& moves, const BlockCollision& blocks) {
            constexpr double kHalf = 0.125, kHeight = 0.25;
            const auto blocked = [&](double x, double y, double z) {
                return blocks.hits(x - kHalf, y, z - kHalf, x + kHalf, y + kHeight, z + kHalf);
            };
            velocity.vel.y -= 0.04;
            glm::dvec3 p = transform.pos;
            bool grounded = false;
            const double ny = p.y + velocity.vel.y;
            if (blocked(p.x, ny, p.z)) {
                if (velocity.vel.y < 0.0) {
                    grounded = true;
                    double lo = ny, hi = p.y;
                    if (!blocked(p.x, hi, p.z)) {
                        for (int i = 0; i < 10; i++) {
                            const double mid = (lo + hi) * 0.5;
                            (blocked(p.x, mid, p.z) ? lo : hi) = mid;
                        }
                        p.y = hi;
                    }
                }
                velocity.vel.y = 0.0;
            } else {
                p.y = ny;
            }
            const double nx = p.x + velocity.vel.x;
            if (blocked(nx, p.y, p.z)) {
                velocity.vel.x = 0.0;
            } else {
                p.x = nx;
            }
            const double nz = p.z + velocity.vel.z;
            if (blocked(p.x, p.y, nz)) {
                velocity.vel.z = 0.0;
            } else {
                p.z = nz;
            }
            const double friction = grounded ? 0.98 * 0.6 : 0.98;
            velocity.vel.x *= friction;
            velocity.vel.z *= friction;
            velocity.vel.y *= 0.98;
            if (grounded && std::fabs(velocity.vel.x) < 1e-3 && std::fabs(velocity.vel.z) < 1e-3) {
                velocity.vel.x = velocity.vel.z = 0.0;
            }
            if (glm::dot(p - transform.pos, p - transform.pos) > 1e-10) {
                transform.pos = p;
                ++moves.moveSerial;
            }
            return grounded;
        }
    }

    void moveDroppedItems(Query<ReadWrite<Transform>, ReadWrite<Velocity>, ReadWrite<MoveSerial>,
                                ReadWrite<DroppedItem>, Without<Collected>>
                              items,
                          Change<OnGround> ground, Shared<BlockCollision> blocks) {
        for (const auto [actor, transform, velocity, moves, item] : items.each()) {
            if (item.moved) {
                item.moved = false;
                transform.pos = item.server->pos;
                ++moves.moveSerial;
                continue;
            }
            const bool fresh =
                item.server && SimClock::Now() - item.server->at < std::chrono::milliseconds(70);
            if (blocks->hits && !fresh) {
                ground.set(actor, step(transform, velocity, moves, *blocks));
            }
        }
    }

    void receiveDroppedItem(Velocity& velocity, DroppedItem& item, const glm::dvec3& pos, bool onGround) {
        const auto now = SimClock::Now();
        if (item.server) {
            const double dt = std::chrono::duration<double>(now - item.server->at).count();
            if (dt > 0.001 && dt < 0.6) {
                velocity.vel = (pos - item.server->pos) / std::max(1.0, dt * 20.0);
            }
        }
        if (onGround) {
            velocity.vel = glm::dvec3(0.0);
        }
        item.server = {pos, now};
        item.moved = true;
    }
}
