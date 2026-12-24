#include "../support/TempDirectory.hpp"
#include "client/systems/resources/ShaderPack.hpp"

#include <gtest/gtest.h>
#include <miniz.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace perlin;
namespace fs = std::filesystem;

TEST(Shaderpack, ReadsFoldersAndArchives) {
    const test::TempDirectory temporary;
    const auto& root = temporary.Path();
    fs::create_directories(root / "Folder" / "nested" / "spirv");
    { std::ofstream(root / "Folder" / "nested" / "spirv" / "vs_terrain.bin", std::ios::binary) << "ABC"; }
    {
        std::ofstream(root / "Folder" / "nested" / "pack.json")
            << R"({"name":"Folder Pack","description":"d"})";
    }

    std::string error;
    ShaderPack& pack = ShaderPack::Instance();
    EXPECT_TRUE(pack.Open(root.string(), "Folder", error));
    EXPECT_TRUE(pack.Active());
    EXPECT_TRUE(pack.HasBackend("spirv"));
    EXPECT_FALSE(pack.HasBackend("dxbc"));
    std::vector<char> bytes;
    EXPECT_TRUE(pack.Read("spirv", "vs_terrain", bytes));
    ASSERT_EQ(bytes.size(), 3);
    EXPECT_EQ(bytes[0], 'A');
    EXPECT_FALSE(pack.Read("spirv", "fs_sky", bytes));
    EXPECT_EQ(pack.Description(), "Folder Pack");

    const std::string zipPath = (root / "Zipped.zip").string();
    EXPECT_TRUE(mz_zip_add_mem_to_archive_file_in_place(zipPath.c_str(), "Top/dxbc/vs_terrain.bin", "XYZW", 4,
                                                        nullptr, 0, 0));
    EXPECT_TRUE(mz_zip_add_mem_to_archive_file_in_place(zipPath.c_str(), "Top/glsl/vs_terrain.bin", "Q", 1,
                                                        nullptr, 0, 0));
    EXPECT_TRUE(pack.Open(root.string(), "Zipped", error));
    EXPECT_TRUE(pack.HasBackend("dxbc"));
    EXPECT_TRUE(pack.HasBackend("glsl"));
    EXPECT_FALSE(pack.HasBackend("spirv"));
    EXPECT_TRUE(pack.Read("dxbc", "vs_terrain", bytes));
    ASSERT_EQ(bytes.size(), 4);
    EXPECT_EQ(bytes[3], 'W');

    EXPECT_FALSE(pack.Open(root.string(), "Missing", error));
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(pack.Active());
}
