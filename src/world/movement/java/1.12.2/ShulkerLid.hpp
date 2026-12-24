#pragma once

#include "world/movement/LidWorld.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

#include <array>
#include <optional>

namespace perlin::physics::java1122 {
    // How far a moving lid carries the body: until it is just out of the way.
    inline std::optional<std::array<double, 3>> LidPush(const ShulkerLid& lid, const Box& body) {
        if (lid.progress == lid.before || lid.progress == 0)
            return std::nullopt;
        // The last push happens before the progress is cut to 1.
        const float way = lid.progress > lid.before ? lid.before + ShulkerLidRules{}.step : lid.progress;
        const Box strip = InWorld(lid, LidStrip(lid, 0.0, 0.5f * way));
        if (!java189::Intersects(strip, body))
            return std::nullopt;

        const std::array forward{strip.x1 - body.x0, strip.y1 - body.y0, strip.z1 - body.z0};
        const std::array back{body.x1 - strip.x0, body.y1 - strip.y0, body.z1 - strip.z0};
        const auto [axis, step] = WayOf(lid);
        std::array<double, 3> push{};
        push[axis] = ((step > 0 ? forward : back)[axis] + 0.01) * step;
        return push;
    }
}
