#pragma once
#include "client/systems/player/component/UsingItem.hpp"

namespace perlin::interaction {
    struct StartUseRequest {
        UsingItem use;
    };
}
