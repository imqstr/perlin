#pragma once
#include "server/player/component/Effects.hpp"
#include "server/player/component/Food.hpp"
#include "server/player/component/Health.hpp"

#include <algorithm>

namespace perlin::server::player {
    // False when there was nothing to heal.
    inline bool Heal(Health& health, const Effects& effects, float amount) {
        if (amount <= 0 || health.value >= effects.MaxHealth())
            return false;
        health.value = std::min(effects.MaxHealth(), health.value + amount);
        return true;
    }

    inline void Exhaust(Food& food, float amount) {
        food.exhaustion = std::min(40.0f, food.exhaustion + amount);
    }
}
