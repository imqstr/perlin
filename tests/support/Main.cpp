#include "Arguments.hpp"
#include "util/EnvVar.hpp"

#include <cstdlib>
#include <gmock/gmock.h>

namespace perlin::test {
    std::vector<std::string>& arguments() {
        static std::vector<std::string> values;
        return values;
    }
}

int main(int argc, char** argv) {
    testing::InitGoogleMock(&argc, argv);
    perlin::test::arguments().assign(argv + 1, argv + argc);
    if (!std::getenv("PERLIN_RESOURCES")) {
        perlin::env::Set("PERLIN_RESOURCES", PERLIN_SOURCE_DIR "/resources");
    }
    return RUN_ALL_TESTS();
}
