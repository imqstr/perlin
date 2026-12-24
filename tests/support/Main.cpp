#include "Arguments.hpp"
#include "TempDirectory.hpp"
#include "util/EnvVar.hpp"

#include <cstdlib>
#include <gmock/gmock.h>
#include <optional>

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
    // Never the settings and the worlds of whoever runs the tests.
    std::optional<perlin::test::TempDirectory> data;
    if (!std::getenv("PERLIN_DATA_DIR"))
        perlin::env::Set("PERLIN_DATA_DIR", data.emplace().Path().string());
    return RUN_ALL_TESTS();
}
