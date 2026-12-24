#pragma once
#include <cstdint>
#include <fstream>
#include <iterator>
#include <vector>

namespace perlin::test {
    // The compiled shaders of this build.
    inline std::vector<uint8_t> shaderPack() {
        std::ifstream in(PERLIN_SHADER_PACK, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
}
