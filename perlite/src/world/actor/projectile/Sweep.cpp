#include "world/actor/projectile/Sweep.hpp"

#include "world/actor/BlockShape.hpp"
#include "world/actor/access/Level.hpp"
#include "world/actor/component/Position.hpp"
#include "world/actor/component/Velocity.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <utility>

namespace perlin::server::actor {
    std::optional<double> enterBox(const Position& from, const Velocity& way, const Position& lowest,
                                   const Position& highest) {
        const std::array origin{from.x, from.y, from.z}, direction{way.x, way.y, way.z},
            low{lowest.x, lowest.y, lowest.z}, high{highest.x, highest.y, highest.z};
        double enter = 0.0, leave = 1.0;
        for (size_t axis = 0; axis < 3; ++axis) {
            if (std::abs(direction[axis]) < 1e-12) {
                if (origin[axis] < low[axis] || origin[axis] > high[axis]) {
                    return std::nullopt;
                }
                continue;
            }
            double first = (low[axis] - origin[axis]) / direction[axis],
                   second = (high[axis] - origin[axis]) / direction[axis];
            if (first > second) {
                std::swap(first, second);
            }
            enter = std::max(enter, first);
            leave = std::min(leave, second);
            if (enter > leave) {
                return std::nullopt;
            }
        }
        return enter;
    }

    std::optional<double> enterBlock(const Level& level, const Position& from, const Velocity& way) {
        struct Axis {
            int cell = 0, step = 1;
            double next = 1e30, perCell = 1e30;
        };
        const auto along = [](double origin, double direction) {
            Axis axis{static_cast<int>(std::floor(origin)), direction > 0 ? 1 : -1};
            if (std::abs(direction) >= 1e-12) {
                const double edge = axis.step > 0 ? axis.cell + 1.0 : static_cast<double>(axis.cell);
                axis.next = (edge - origin) / direction;
                axis.perCell = std::abs(1.0 / direction);
            }
            return axis;
        };
        Axis x = along(from.x, way.x), y = along(from.y, way.y), z = along(from.z, way.z);
        double t = 0.0;
        for (int cells = 0; cells < 64 && t <= 1.0; ++cells) {
            if (BlockSolid(level.block(x.cell, y.cell, z.cell))) {
                return t;
            }
            Axis& crossed = x.next < y.next && x.next < z.next ? x : y.next < z.next ? y : z;
            t = crossed.next;
            crossed.next += crossed.perCell;
            crossed.cell += crossed.step;
        }
        return std::nullopt;
    }
}
