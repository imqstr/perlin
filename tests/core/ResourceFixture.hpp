#pragma once

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace perlin::test {
    // Read the reference bytes independently of Perlin's resource and file loaders.
    inline std::string ReadResourceFixture(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>(input), {}};
    }
}
