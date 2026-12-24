#pragma once
#include "world/item/Items.hpp"

#include <string_view>

namespace perlin::ui {
    constexpr int MaxDurability(std::string_view item) {
        return items::find(item).maxDurability;
    }

    constexpr int ArmorPoints(std::string_view item) {
        return items::find(item).armorPoints;
    }

    constexpr bool IsFood(std::string_view item) {
        return items::isConsumed(items::find(item));
    }

    constexpr bool CanEatNow(std::string_view item, int hunger) {
        return items::canConsume(items::find(item), hunger);
    }
}
