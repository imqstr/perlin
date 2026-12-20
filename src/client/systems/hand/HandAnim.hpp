#pragma once
#include "client/systems/model/HudState.hpp"

#include <algorithm>

namespace perlin::hand {

    inline int ModifiedSwingTicks(int itemTicks, int fastAmplifier, int slowAmplifier) {
        if (fastAmplifier >= 0)
            return itemTicks - fastAmplifier - 1;
        if (slowAmplifier >= 0)
            return itemTicks + 2 * slowAmplifier + 2;
        return itemTicks;
    }

    inline int SwingTicks(int itemTicks, int fastAmplifier, int slowAmplifier) {
        const int ticks = ModifiedSwingTicks(itemTicks, fastAmplifier, slowAmplifier);
        return fastAmplifier >= 0 ? std::max(1, ticks) : ticks;
    }

    struct Swing {
        bool swinging = false;
        bool offhand = false;
        int time = 0;
        int duration = 6;
        float anim = 0, oAnim = 0;

        void Start(bool off = false) {
            if (swinging && time < duration / 2 && time >= 0)
                return;
            time = -1;
            swinging = true;
            if (offhand != off)
                oAnim = anim = 0.0f;
            offhand = off;
        }

        void Tick(int ticks) {
            if (ticks <= 0) {
                swinging = false;
                time = 0;
                duration = 1;
                anim = oAnim = 0.0f;
                return;
            }
            duration = ticks;
            oAnim = anim;
            if (swinging && ++time >= duration) {
                swinging = false;
                time = 0;
            } else if (!swinging) {
                time = 0;
            }
            anim = swinging ? static_cast<float>(time) / static_cast<float>(duration) : 0.0f;
        }

        float Progress(float partial) const {
            float d = anim - oAnim;
            // Only a reset to zero wraps the swing. A duration change can also
            // reduce the phase, but interpolating through 1 would overshoot it.
            if (d < 0.0f && anim == 0.0f)
                d += 1.0f;
            return oAnim + d * partial;
        }
    };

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
