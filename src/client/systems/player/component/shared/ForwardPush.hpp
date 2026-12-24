#pragma once
#include "client/systems/player/component/shared/Button.hpp"

namespace perlin::movement {
    // Held while the player moves forward fast enough to sprint.
    using ForwardPush = Button<struct ForwardStick>;
}
