#pragma once
#include <cstdlib>
#include <string>
#include <string_view>

namespace perlin::test {
    inline std::string sourcePath(std::string_view name) {
        return std::string(PERLIN_SOURCE_DIR "/").append(name);
    }
    inline std::string testData(std::string_view name) {
        return sourcePath("tests/data/").append(name);
    }
    // The extracted vanilla resource pack of Bedrock, which is not in the repository. Empty when not given.
    inline std::string vanillaPack() {
        const char* path = std::getenv("PERLIN_VANILLA_PACK");
        return path ? path : "";
    }
}
