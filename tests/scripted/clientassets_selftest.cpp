#include "../support/Arguments.hpp"

#include <filesystem>
#include <gtest/gtest.h>

#include <miniz.h>

#include "client/systems/resources/ClientAssets.hpp"
#include "client/systems/resources/TextureLoader.hpp"

TEST(ClientAssets, FolderIsReady) {
    const auto& arguments = perlin::test::arguments();
    ASSERT_EQ(arguments.size(), 2) << "expects a client archive or --check-ready, and a data folder";
    if (arguments[0] != "--check-ready")
        GTEST_SKIP();
    EXPECT_TRUE(perlin::clientassets::Ready(arguments[1]));
}

TEST(ClientAssets, BuildsFromTheClientArchive) {
    const auto& arguments = perlin::test::arguments();
    ASSERT_EQ(arguments.size(), 2) << "expects a client archive or --check-ready, and a data folder";
    if (arguments[0] == "--check-ready")
        GTEST_SKIP();
    EXPECT_TRUE(perlin::clientassets::BuildFromJar(arguments[0], arguments[1]));
    EXPECT_TRUE(perlin::clientassets::Ready(arguments[1]));

    mz_zip_archive jar{};
    ASSERT_TRUE(mz_zip_reader_init_file(&jar, arguments[0].c_str(), 0));
    struct Asset {
        const char* source;
        const char* cached;
    };
    const Asset assets[] = {
        {"assets/minecraft/textures/item/spyglass_model.png", "spyglass_model.png"},
        {"assets/minecraft/textures/environment/rain.png", "weather_rain.png"},
        {"assets/minecraft/textures/environment/snow.png", "weather_snow.png"},
    };

    for (const auto& asset : assets) {
        SCOPED_TRACE(asset.cached);
        size_t size = 0;
        void* bytes = mz_zip_reader_extract_file_to_heap(&jar, asset.source, &size, 0);
        perlin::Texture expected;
        EXPECT_TRUE(bytes &&
                    perlin::LoadTextureMemory(static_cast<const unsigned char*>(bytes), size, expected));
        mz_free(bytes);
        const auto path = std::filesystem::path(perlin::clientassets::Directory(arguments[1])) / asset.cached;
        perlin::Texture actual;
        EXPECT_TRUE(perlin::LoadTexture(path.string(), actual));
        EXPECT_EQ(actual.width, expected.width);
        EXPECT_EQ(actual.height, expected.height);
        EXPECT_EQ(actual.pixels, expected.pixels);
    }
    mz_zip_reader_end(&jar);
}
