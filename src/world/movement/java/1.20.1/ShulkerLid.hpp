#pragma once

#include "world/movement/LidWorld.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"

#include <array>
#include <optional>

namespace perlin::physics::java1201 {
    // How far an opening lid carries the body: always the same distance, about twice its own.
    inline std::optional<std::array<double, 3>> LidPush(const ShulkerLid& lid, const Box& body) {
        if (lid.progress <= lid.before)
            return std::nullopt;
        // The progress is not halved here, so the strip runs ahead of the lid.
        const Box strip = InWorld(lid, LidStrip(lid, lid.before, lid.progress));
        if (!java189::Intersects(strip, body))
            return std::nullopt;

        const std::array size{strip.x1 - strip.x0, strip.y1 - strip.y0, strip.z1 - strip.z0};
        const auto [axis, step] = WayOf(lid);
        std::array<double, 3> push{};
        push[axis] = (size[axis] + 0.01) * step;
        return push;
    }
}
