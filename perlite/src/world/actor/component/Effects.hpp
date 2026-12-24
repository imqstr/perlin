#pragma once
#include "world/actor/component/StatusEffect.hpp"

#include <map>

namespace perlin::server::actor {
    struct Effects {
        std::map<int, StatusEffect> active;
    };
}
