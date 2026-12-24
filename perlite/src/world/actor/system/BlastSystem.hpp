#pragma once
#include "world/actor/combat/Blasts.hpp"

namespace perlin::server::actor {
    inline void setOffBlasts(Blasts blasts) {
        blasts.run();
    }
}
