#include "util/LevelDat.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <string>

TEST(LevelDatUtf8, RoundTripsUnicodePaths) {
    namespace fs = std::filesystem;
    using namespace perlin;
    const auto suffix = std::chrono::steady_clock::now().time_since_epoch().count();
    const fs::path directory = fs::temp_directory_path() / ("perlin-leveldat-" + std::to_string(suffix));
    fs::create_directories(directory);
    struct Cleanup {
        fs::path directory;
        ~Cleanup() {
            std::error_code ec;
            fs::remove_all(directory, ec);
        }
    } cleanup{directory};
    for (const fs::path& filename : {fs::path("level.dat"), fs::path(u8"\u4e16\u754c-\u00e9-level.dat")}) {
        const fs::path file = directory / filename;
        nbt::Value original;
        original.SetString("LevelName", "Perlin test world");
        nbt::Value decoded;
        uint32_t version = 0;
        ASSERT_TRUE(WriteLevelDat(file, original, 10)) << "level.dat round trip failed";
        ASSERT_TRUE(fs::exists(file));
        ASSERT_TRUE(ReadLevelDat(file, decoded, version));
        ASSERT_EQ(version, 10);
        ASSERT_EQ(decoded.String("LevelName"), "Perlin test world");
    }
}
