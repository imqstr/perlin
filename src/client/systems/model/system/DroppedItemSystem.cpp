#include "client/systems/model/system/DroppedItemSystem.hpp"

#include "client/systems/model/component/Actor.hpp"
#include "client/systems/model/component/BlockCollision.hpp"
#include "client/systems/model/component/Collected.hpp"
#include "client/systems/model/component/DroppedItem.hpp"
#include "util/SimClock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace perlin::entity {
    namespace {
        void step(Actor& e, const BlockCollision& blocks) {
            constexpr double kHalf = 0.125, kHeight = 0.25;
            const auto blocked = [&](double x, double y, double z) {
                return blocks.hits(x - kHalf, y, z - kHalf, x + kHalf, y + kHeight, z + kHalf);
            };
            e.vel.y -= 0.04;
            glm::dvec3 p = e.pos;
            bool grounded = false;
            const double ny = p.y + e.vel.y;
            if (blocked(p.x, ny, p.z)) {
                if (e.vel.y < 0.0) {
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
                e.vel.y = 0.0;
            } else {
                p.y = ny;
            }
            const double nx = p.x + e.vel.x;
            if (blocked(nx, p.y, p.z)) {
                e.vel.x = 0.0;
            } else {
                p.x = nx;
            }
            const double nz = p.z + e.vel.z;
            if (blocked(p.x, p.y, nz)) {
                e.vel.z = 0.0;
            } else {
                p.z = nz;
            }
            const double friction = grounded ? 0.98 * 0.6 : 0.98;
            e.vel.x *= friction;
            e.vel.z *= friction;
            e.vel.y *= 0.98;
            if (grounded && std::fabs(e.vel.x) < 1e-3 && std::fabs(e.vel.z) < 1e-3) {
                e.vel.x = e.vel.z = 0.0;
            }
            if (glm::dot(p - e.pos, p - e.pos) > 1e-10) {
                e.pos = p;
                e.moveSerial++;
            }
            e.onGround = grounded;
        }
    }

    void moveDroppedItems(entt::registry& world) {
        const auto& blocks = world.ctx().get<BlockCollision>();
        const auto items = world.view<Actor, DroppedItem>(entt::exclude<Collected>);
        for (const auto [handle, e, item] : items.each()) {
            if (item.moved) {
                item.moved = false;
                e.pos = item.server->pos;
                e.moveSerial++;
                continue;
            }
            const bool fresh =
                item.server && SimClock::Now() - item.server->at < std::chrono::milliseconds(70);
            if (blocks.hits && !fresh) {
                step(e, blocks);
            }
        }
    }

    void receiveDroppedItem(Actor& e, DroppedItem& item, const glm::dvec3& pos, bool onGround) {
        const auto now = SimClock::Now();
        if (item.server) {
            const double dt = std::chrono::duration<double>(now - item.server->at).count();
            if (dt > 0.001 && dt < 0.6) {
                e.vel = (pos - item.server->pos) / std::max(1.0, dt * 20.0);
            }
        }
        if (onGround) {
            e.vel = glm::dvec3(0.0);
        }
        item.server = {pos, now};
        item.moved = true;
        e.onGround = onGround;
    }
}
