#pragma once
#include "client/systems/player/component/bedrock/interaction/UsingItem.hpp"

namespace perlin::interaction {
    struct StartUseRequest {
        UsingItem use;
    };
}
