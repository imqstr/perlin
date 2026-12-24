#pragma once
#include <algorithm>
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace perlin::server::actor {
    constexpr std::array<std::string_view, 16> kWoolColors = {
        "white",      "orange", "magenta", "light_blue", "yellow", "lime",  "pink", "gray",
        "light_gray", "cyan",   "purple",  "blue",       "brown",  "green", "red",  "black"};

    inline std::string woolOf(int color) {
        return "minecraft:" + std::string(kWoolColors[static_cast<size_t>(std::clamp(color, 0, 15))]) +
               "_wool";
    }

    // The colour that a dye gives.
    inline std::optional<int> dyeColor(std::string_view item) {
        for (size_t i = 0; i < kWoolColors.size(); ++i) {
            if (item == "minecraft:" + std::string(kWoolColors[i]) + "_dye") {
                return static_cast<int>(i);
            }
        }
        return std::nullopt;
    }
}
