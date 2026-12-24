#include "client/systems/storage/LegacyWorld.hpp"
#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>
#include <fstream>
TEST(LegacyWorld, FindsOldMarkers) {
    namespace fs = std::filesystem;
    using perlin::screen::IsLegacyExternalWorld;
    const auto root =
        fs::temp_directory_path() /
        ("perlin-world-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(root);
    std::ofstream(root / "level.dat", std::ios::binary) << "preserve me";
    EXPECT_FALSE(IsLegacyExternalWorld(root));
    for (auto marker : {"BDS\n", "BDS\r\n", "BDS"}) {
        std::ofstream(root / ".perlin-software", std::ios::binary) << marker;
        EXPECT_TRUE(IsLegacyExternalWorld(root));
    }
    for (auto marker : {"", "Perlite\n", "BDSunknown\n"}) {
        std::ofstream(root / ".perlin-software", std::ios::binary) << marker;
        EXPECT_FALSE(IsLegacyExternalWorld(root));
    }
    std::ifstream in(root / "level.dat", std::ios::binary);
    std::string data;
    std::getline(in, data);
    in.close();
    EXPECT_EQ(data, "preserve me");
    fs::remove_all(root);
}
