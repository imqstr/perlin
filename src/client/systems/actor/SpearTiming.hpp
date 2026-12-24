#pragma once
#include "world/item/Items.hpp"

#include <string_view>

namespace perlin::bedrock {
    using SpearTiming = items::SpearTiming;

    constexpr const SpearTiming* FindSpear(std::string_view item) {
        return items::find(item).spear;
    }

    constexpr int BaseSwingTicks(std::string_view item) {
        const auto* spear = FindSpear(item);
        return spear ? spear->swingTicks : 6;
    }
}
