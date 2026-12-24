#include "world/actor/system/PathSystem.hpp"

#include "world/actor/ai/GroundNavigation.hpp"
#include "world/level/block/Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace perlin::server::actor {
    namespace {
        using navigation::Node;

        class Ground {
        public:
            Ground(const Level& level, const Body& body) : level(level), body(body) {}

            bool stands(Node n) const {
                return n.y >= kMinY && n.y < kMinY + kHeight - 1 && !dangerous(n) &&
                       level.solid(n.x + 0.5, n.y - 0.25, n.z + 0.5) &&
                       !level.collides(body, n.x + 0.5, n.y, n.z + 0.5);
            }
            bool reaches(Node from, Node to) const {
                if (to.y > from.y) {
                    return !level.collides(body, from.x + 0.5, to.y, from.z + 0.5);
                }
                return to.y == from.y || !level.collides(body, to.x + 0.5, from.y, to.z + 0.5);
            }

        private:
            bool dangerous(Node n) const {
                if (!level.loaded(n.x, n.z)) {
                    return true;
                }
                for (const int y : {n.y - 1, n.y}) {
                    const std::string name = BlockRegistry::Instance().Name(level.block(n.x, y, n.z));
                    if (name.contains("lava") || name.contains("fire") || name.contains("cactus") ||
                        name.contains("magma")) {
                        return true;
                    }
                }
                return false;
            }

            const Level& level;
            Body body;
        };

        Node nodeAt(double x, double y, double z) {
            const auto at = blockAt(x, y, z);
            return {at.x, at.y, at.z};
        }

        // Whether the way is free that a mob would walk straight ahead.
        bool blockedAhead(const Ground& ground, const Position& from, int height, double dx, double dz,
                          double length) {
            for (double way = 0.8; way < std::min(4.0, length + 0.1); way += 0.8) {
                const auto at = nodeAt(from.x + dx * way / length, height, from.z + dz * way / length);
                if (!ground.stands(at)) {
                    return true;
                }
            }
            return false;
        }

        // Skips the points that the mob has reached. False when there is nothing left to follow.
        bool advance(GroundPath& path, const Position& position, const Ground& ground) {
            for (; path.next < path.nodes.size(); ++path.next) {
                const Node node = path.nodes[path.next];
                if (std::abs(node.x + 0.5 - position.x) >= 0.38 ||
                    std::abs(node.z + 0.5 - position.z) >= 0.38 || std::abs(node.y - position.y) >= 0.75) {
                    return ground.stands(node);
                }
            }
            return false;
        }
    }

    void findPath(Self<ReadWrite<Goal>, Read<Position>, Read<Age>, Has<Creature>,
                       Without<Flies, Swims, InWater>, Maybe<OnGround, PathDelay>, Shape>
                      self,
                  Reach<GroundPath> paths, Change<GroundPath> path, Change<PathDelay> delays,
                  Shared<Level> level, SharedWrite<Budget> budget) {
        constexpr int kSearchEveryTicks = 20;
        const auto [goal, position, age] = *self;
        const Ground ground(*level, bodyOf(self, self));
        const Node start = nodeAt(position.x, position.y + 0.1, position.z);
        const Node end = nodeAt(goal.nextX, goal.nextY, goal.nextZ);
        if (const auto* known = paths.find<GroundPath>(self);
            known && (navigation::Distance(known->goal, end) > 3 ||
                      !advance(*paths.find<GroundPath>(self), position, ground))) {
            path.remove(self);
        }
        const auto* delay = self.find<PathDelay>();
        if (!paths.find<GroundPath>(self) && self.has<OnGround>() &&
            (!delay || age.ticks >= delay->untilAge) && budget->pathSearches > 0) {
            const double dx = goal.nextX - position.x, dz = goal.nextZ - position.z,
                         length = std::hypot(dx, dz);
            if (blockedAhead(ground, position, start.y, dx, dz, length) && length > 1.0) {
                --budget->pathSearches;
                auto nodes = navigation::Find(
                    start, end,
                    [&](Node at) {
                        return ground.stands(at);
                    },
                    [&](Node from, Node to) {
                        return ground.reaches(from, to);
                    });
                if (!nodes.empty()) {
                    path.put(self, {std::move(nodes), 0, end});
                }
                delays.put(self, {age.ticks + kSearchEveryTicks});
            }
        }
        if (const auto* known = paths.find<GroundPath>(self)) {
            const Node node = known->nodes[known->next];
            goal.nextX = node.x + 0.5;
            goal.nextY = node.y;
            goal.nextZ = node.z + 0.5;
        }
    }
}
