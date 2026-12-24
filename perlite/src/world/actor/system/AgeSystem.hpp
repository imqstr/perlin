#pragma once
#include "world/actor/system/System.hpp"

namespace perlin::server::actor {
    inline void growOlder(Self<ReadWrite<Age>> self) {
        const auto [age] = *self;
        ++age.ticks;
    }
}
