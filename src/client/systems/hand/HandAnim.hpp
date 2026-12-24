#pragma once
#include "client/systems/hand/Swing.hpp"
#include "client/systems/hud/HudState.hpp"

#include <algorithm>

namespace perlin::hand {
    inline void TickEquip(ui::HudItem& shown, int& shownSlot, float& height, const ui::HudItem& item,
                          int slot, bool sameItem, float attackStrength = 1.0f) {
        const bool slotChanged = slot != shownSlot;
        const bool lower = !(shown.Empty() && item.Empty()) && (slotChanged || !sameItem);
        if (!lower && sameItem)
            shown = item;
        const float raised = attackStrength * attackStrength * attackStrength;
        height += std::clamp((lower ? 0.0f : raised) - height, -0.4f, 0.4f);

        if (height <= 0.1f) {
            shown = item;
            shownSlot = slot;
        }
    }
}
