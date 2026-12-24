#pragma once
#include <cstdint>
#include <map>

namespace perlin::server::actor {
    struct StatusEffect {
        int amplifier = 0, ticks = 0;
        uint64_t shooter = 0;
    };

    struct Effects {
        std::map<int, StatusEffect> active;
    };
}
