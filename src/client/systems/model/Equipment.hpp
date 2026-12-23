#pragma once
#include "client/systems/model/HudState.hpp"

#include <array>

namespace perlin {
    struct Equipment {
        std::array<ui::HudItem, 9> hotbar;
        ui::HudItem offhand;
        std::array<ui::HudItem, 4> armor;
        int selected = 0;

        const ui::HudItem& held() const {
            return hotbar[selected];
        }
        const ui::HudItem& inHand(bool offHand) const {
            return offHand ? offhand : held();
        }
    };
}
