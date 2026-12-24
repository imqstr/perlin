#pragma once
#include "network/java/JavaInventory.hpp"

#include <algorithm>
#include <cstdint>

namespace perlin::java {
    // Attack speed is an attribute, not a weapon timer. A hit or a miss resets it; mining does not.
    struct AttackCooldown {
        double speed = 4.0;
        uint64_t ticks = 0;
        Slot lastItem;

        float Period() const {
            return static_cast<float>(1.0 / speed * 20.0);
        }
        float Strength(float partial) const {
            return speed > 0.0 ? std::clamp((static_cast<float>(ticks) + partial) / Period(), 0.f, 1.f) : 0.f;
        }
        void Tick(const Slot& held) {
            const bool same = (Empty(held) && Empty(lastItem)) ||
                              (!Empty(held) && !Empty(lastItem) && held.id == lastItem.id &&
                               (Damageable(held.id) || held.damage == lastItem.damage));
            ticks = same ? ticks + 1 : 0;
            lastItem = held;
        }
    };
}
