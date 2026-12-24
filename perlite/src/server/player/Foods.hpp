#pragma once
#include <optional>
#include <string>

namespace perlin::server {
    struct FoodInfo {
        int nutrition = 0;
        float saturation = 0.0f;
        bool always = false; // also on a full stomach
        int ticks = 32;
        const char* leftover = nullptr;
    };

    // What eating or drinking an item gives; nothing for an item that is not food.
    std::optional<FoodInfo> FoodOf(const std::string& item);
}
