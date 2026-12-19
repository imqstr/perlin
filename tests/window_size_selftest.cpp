#include "client/platform/WindowSize.hpp"

#include <cstdio>

using perlin::ParseWindowSize;

namespace {
    int failures = 0;
    void Check(bool ok, const char* what, int line) {
        if (!ok) {
            std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
            failures++;
        }
    }
#define CHECK(x) Check((x), #x, __LINE__)
}

int main() {
    const auto hd = ParseWindowSize("1920x1080");
    CHECK(hd.Valid() && hd.width == 1920 && hd.height == 1080);
    const auto upper = ParseWindowSize("640X360");
    CHECK(upper.Valid() && upper.width == 640 && upper.height == 360);
    CHECK(ParseWindowSize("64x64").Valid());
    CHECK(ParseWindowSize("16384x16384").Valid());
    CHECK(!ParseWindowSize("").Valid());
    CHECK(!ParseWindowSize("1920").Valid());
    CHECK(!ParseWindowSize("1920x").Valid());
    CHECK(!ParseWindowSize("x1080").Valid());
    CHECK(!ParseWindowSize("63x480").Valid());
    CHECK(!ParseWindowSize("16385x480").Valid());
    CHECK(!ParseWindowSize("-640x480").Valid());
    CHECK(!ParseWindowSize("640x480px").Valid());
    CHECK(!ParseWindowSize("640 x 480").Valid());
    if (failures) {
        std::fprintf(stderr, "window_size_selftest FAILED (%d)\n", failures);
        return 1;
    }
    std::puts("window_size_selftest passed");
    return 0;
}
