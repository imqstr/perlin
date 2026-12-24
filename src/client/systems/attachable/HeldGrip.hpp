#pragma once
#include <cstdint>

namespace perlin {
    // How the Bedrock client turns the picture of an item in a hand that is seen from outside.
    enum class HeldGrip : uint8_t { Flat, Tool, Rod, Arrow, Totem };
}
