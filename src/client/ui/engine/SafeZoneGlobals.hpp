#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <charconv>
#include <cmath>
#include <cstdint>
#include <glm/vec2.hpp>
#include <string>
#include <system_error>
namespace perlin::ui::engine {
    inline UiGlobalVariables makeSafeZoneGlobals(glm::uvec2 totalPixels, glm::vec2 scale, glm::vec2 screenPosition) {
        UiGlobalVariables globals;
        auto inset = [&](int axis, bool leading) -> UiValue {
            const auto length = totalPixels[axis];
            const double f = (1. - scale[axis] + (leading ? screenPosition[axis] : -screenPosition[axis])) * .5;
            if (f == 0. || !std::isfinite(f) || !length) return std::int64_t{};
            const auto v = std::trunc(length * f * 100.) / length;
            char buffer[64];
            const auto [end, error] = std::to_chars(buffer, buffer + sizeof(buffer), v, std::chars_format::fixed, 2);
            if (error != std::errc{}) return std::int64_t{};
            return std::string(buffer, end) + "%";
        };
        const UiValue full{ std::string("100%") };
        globals.mSizes["$left_horizontal_safezone_size"] = { inset(0, true), full };
        globals.mSizes["$right_horizontal_safezone_size"] = { inset(0, false), full };
        globals.mSizes["$top_vertical_safezone_size"] = { full, inset(1, true) };
        globals.mSizes["$bottom_vertical_safezone_size"] = { full, inset(1, false) };
        return globals;
    }
} // namespace perlin::ui::engine
