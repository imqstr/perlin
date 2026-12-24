#pragma once

#include <cstdint>

namespace perlin {
    // Whose player model and arm poses a session uses.
    enum class PlayerModel : uint8_t { Bedrock, Java189, Java1122, Java1201 };
}
