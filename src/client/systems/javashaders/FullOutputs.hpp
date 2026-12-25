#pragma once
#include "client/systems/javashaders/Transform.hpp"

#include <cstdint>

namespace perlin::jshader {
    // Bit N is set when every pixel of a full-screen pass certainly writes all of fragment output N.
    uint32_t FullOutputs(const ProgramResult& program);
}
