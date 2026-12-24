#pragma once
#include <string>
#include <vector>

namespace perlin::test {
    // What a fixture script passes to the program, without the GoogleTest flags.
    std::vector<std::string>& arguments();
}
