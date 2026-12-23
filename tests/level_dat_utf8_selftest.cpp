#include "util/LevelDat.hpp"

#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>

int main() {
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
        if (!WriteLevelDat(file, original, 10) || !fs::exists(file) ||
            !ReadLevelDat(file, decoded, version) || version != 10 ||
            decoded.String("LevelName") != "Perlin test world") {
            std::cerr << "level.dat round trip failed\n";
            return 1;
        }
    }
    std::cout << "level.dat ASCII and UTF-8 path round trips passed\n";
}
