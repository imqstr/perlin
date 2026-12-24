#pragma once
#include "world/movement/java/1.8.9/Physics.hpp"

#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

// EntityRenderer.getMouseOver of 1.8.9 with the ray tests of World, Block and AxisAlignedBB.
namespace perlin::physics::java189 {
    struct RayHit {
        glm::dvec3 point;
        int face;
    };

    struct BlockAim {
        glm::ivec3 cell{0};
        int face = 1;
        glm::dvec3 point{0.0};
    };

    // Where the segment enters the box, or where it leaves when it starts inside.
    inline std::optional<RayHit> Intercept(const Box& box, const glm::dvec3& from, const glm::dvec3& to) {
        // West, east, down, up, north and south, like the client tries them.
        static constexpr int faces[3][2] = {{4, 5}, {0, 1}, {2, 3}};
        const glm::dvec3 lo(box.x0, box.y0, box.z0), hi(box.x1, box.y1, box.z1), way = to - from;
        std::optional<RayHit> best;
        double nearest = 0;
        for (int axis = 0; axis < 3; ++axis) {
            constexpr double parallel = 1.0000000116860974E-7;
            if (way[axis] * way[axis] < parallel) {
                continue;
            }
            for (int side = 0; side < 2; ++side) {
                const double plane = side == 0 ? lo[axis] : hi[axis];
                const double part = (plane - from[axis]) / way[axis];
                if (part < 0 || part > 1) {
                    continue;
                }
                const glm::dvec3 point = from + way * part;
                const int u = (axis + 1) % 3, v = (axis + 2) % 3;
                if (point[u] < lo[u] || point[u] > hi[u] || point[v] < lo[v] || point[v] > hi[v]) {
                    continue;
                }
                const glm::dvec3 off = point - from;
                const double distance = off.x * off.x + off.y * off.y + off.z * off.z;
                if (!best || distance < nearest) {
                    best = {point, faces[axis][side]};
                    nearest = distance;
                }
            }
        }
        return best;
    }

    // MathHelper.sqrt_double gives a float.
    inline double AimDistance(const glm::dvec3& a, const glm::dvec3& b) {
        const glm::dvec3 off = a - b;
        return static_cast<float>(std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z));
    }

    struct BlockTrace {
        std::optional<BlockAim> hit;
        // Without a hit: where the ray entered the last cell that cannot be aimed at.
        std::optional<glm::dvec3> passed;
    };

    // `boxes` gives the boxes of a cell, relative to it. `passable` tells whether it holds air, a liquid
    // or fire.
    template <class Boxes, class Passable>
    BlockTrace TraceBlocks(glm::dvec3 from, const glm::dvec3& to, const Boxes& boxes,
                           const Passable& passable) {
        const auto cellOf = [](const glm::dvec3& p) {
            return glm::ivec3(glm::floor(p));
        };
        const auto test = [&](const glm::ivec3& cell) -> std::optional<BlockAim> {
            std::optional<BlockAim> best;
            const glm::dvec3 base(cell);
            const glm::dvec3 start = from - base, end = to - base;
            double nearest = 0;
            for (const Box& box : boxes(cell)) {
                const auto hit = Intercept(box, start, end);
                if (!hit) {
                    continue;
                }
                const glm::dvec3 off = hit->point - start;
                const double distance = glm::dot(off, off);
                if (!best || distance < nearest) {
                    best = BlockAim{cell, hit->face, hit->point + base};
                    nearest = distance;
                }
            }
            return best;
        };
        const glm::ivec3 last = cellOf(to);
        glm::ivec3 cell = cellOf(from);
        BlockTrace trace;
        if (!passable(cell)) {
            if (auto hit = test(cell)) {
                trace.hit = hit;
                return trace;
            }
        }
        constexpr int mostCells = 200;
        for (int i = 0; i <= mostCells && cell != last; ++i) {
            constexpr double never = 999.0;
            const glm::dvec3 way = to - from;
            glm::dvec3 border(never), part(never);
            for (int axis = 0; axis < 3; ++axis) {
                if (last[axis] == cell[axis]) {
                    continue;
                }
                border[axis] = last[axis] > cell[axis] ? cell[axis] + 1.0 : cell[axis];
                part[axis] = (border[axis] - from[axis]) / way[axis];
                if (part[axis] == 0) {
                    part[axis] = -1.0E-4;
                }
            }
            const int axis = part.x < part.y && part.x < part.z ? 0 : part.y < part.z ? 1 : 2;
            const bool backwards = last[axis] <= cell[axis];
            from += way * part[axis];
            from[axis] = border[axis];
            cell = cellOf(from);
            cell[axis] -= backwards ? 1 : 0;
            if (passable(cell)) {
                trace.passed = from;
            } else if (auto hit = test(cell)) {
                trace.hit = hit;
                return trace;
            }
        }
        return trace;
    }

    struct EntityAim {
        size_t index;
        glm::dvec3 point;
    };

    struct AimTarget {
        Box box; // with the border that can be aimed at
    };

    // The entity in front of the block, in the order of the client's chunk sections. With the eye inside
    // of several boxes the last one counts, and a box behind them takes their place.
    // `blocked` is how far the ray reaches through the blocks.
    inline std::optional<EntityAim> PickEntity(const glm::dvec3& eye, const glm::dvec3& end, double blocked,
                                               const std::vector<AimTarget>& targets) {
        std::optional<EntityAim> best;
        double nearest = blocked;
        for (size_t i = 0; i < targets.size(); ++i) {
            const Box& box = targets[i].box;
            const auto hit = Intercept(box, eye, end);
            const bool inside = eye.x > box.x0 && eye.x < box.x1 && eye.y > box.y0 && eye.y < box.y1 &&
                                eye.z > box.z0 && eye.z < box.z1;
            if (inside) {
                best = {i, hit ? hit->point : eye};
                nearest = 0;
            } else if (hit) {
                const double distance = AimDistance(eye, hit->point);
                if (distance < nearest || nearest == 0) {
                    best = {i, hit->point};
                    nearest = distance;
                }
            }
        }
        if (best && nearest >= blocked) {
            best.reset();
        }
        return best;
    }
}
