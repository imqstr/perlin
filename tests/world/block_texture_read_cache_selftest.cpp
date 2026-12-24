#include "client/systems/blocks/BlockTextureReadCache.hpp"
#include "client/systems/resources/TextureStems.hpp"
#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <fstream>
using namespace perlin;
namespace fs = std::filesystem;
TEST(BlockTextureReadCache, IndexFindsFilesIgnoringCase) {
    const perlin::test::TempDirectory temporary;
    const auto& dir = temporary.Path();
    fs::create_directories(dir / "textures");
    std::ofstream(dir / "textures" / "sheet.PNG").put('x');
    std::ofstream(dir / "textures" / "flat.texture_set.json").put('x');
    BlockTextureDirectoryIndex index;
    auto candidate = [&](std::string_view name) {
        return (dir / "textures" / name).string();
    };
    EXPECT_TRUE(index.MaybeContains(candidate("sheet.png")));
    EXPECT_TRUE(index.MaybeContains(candidate("flat.tga")));
    for (int i = 0; i < 10000; ++i)
        ASSERT_FALSE(index.MaybeContains(candidate("missing" + std::to_string(i) + ".png")));
    EXPECT_FALSE(index.MaybeContains((dir / "absent" / "file.png").string()));
    std::ofstream(dir / "textures" / "new.png").put('x');
    index.Clear();
    EXPECT_TRUE(index.MaybeContains(candidate("new.png")));
    EXPECT_TRUE(index.MaybeContains(candidate("SHEET~1.PNG")));
}

TEST(BlockTextureReadCache, DecodesEachFileOnce) {
    BlockTextureReadCache cache;
    Texture scratch;
    int decodes = 0;
    auto load = [&](const std::string& p, Texture& out) {
        ++decodes;
        if (p.find("missing") != std::string::npos)
            return false;
        out = Texture{256, 256, std::vector<unsigned char>(256 * 256 * 4)};
        for (int y = 0; y < 256; ++y)
            for (int x = 0; x < 256; ++x) {
                const auto off = (y * 256 + x) * 4;
                out.pixels[off] = x;
                out.pixels[off + 1] = y;
                out.pixels[off + 3] = 255;
            }
        return true;
    };
    for (int i = 0; i < 256; ++i) {
        const auto* t =
            cache.Read(i % 2 ? "pack/textures/./sheet.png" : "pack/textures/sheet.png", scratch, load);
        ASSERT_TRUE(t);
        const int x = i % 16 * 16, y = i / 16 * 16;
        const float uv[4] = {x / 256.f, y / 256.f, (x + 16) / 256.f, (y + 16) / 256.f};
        auto c = CropBlockTexture(*t, uv);
        ASSERT_EQ(c.width, 16);
        ASSERT_EQ(c.height, 16);
        ASSERT_EQ(c.pixels[0], x);
        ASSERT_EQ(c.pixels[1], y);
        ASSERT_EQ(c.pixels.back(), 255);
        ASSERT_FALSE(cache.Read("pack/textures/missing.png", scratch, load));
    }
    EXPECT_EQ(decodes, 2);
    cache.Clear();
    EXPECT_TRUE(cache.Read("pack/textures/sheet.png", scratch, load));
    EXPECT_EQ(decodes, 3);
}

TEST(BlockTextureReadCache, ResolvesThroughThePackStack) {
    const perlin::test::TempDirectory temporary;
    const auto& dir = temporary.Path();
    BlockTextureDirectoryIndex index;
    Texture scratch;
    // Preserve pack precedence and cache both resolutions and misses until a generation change.
    fs::create_directories(dir / "high" / "textures");
    fs::create_directories(dir / "low" / "textures");
    for (auto pack : {"high", "low"})
        std::ofstream(dir / pack / "textures" / "sheet.png").put('x');
    const std::vector<std::string> dirs{(dir / "high").string(), (dir / "low").string()};
    const std::vector<std::string> tries{"textures/sheet.tga", "textures/sheet.png"};
    int searches = 0;
    auto read = [&](const std::string& path) -> const Texture* {
        ++searches;
        if (path.find("high") != std::string::npos && path.ends_with("sheet.png"))
            return &scratch;
        return nullptr;
    };
    for (int i = 0; i < 256; ++i)
        ASSERT_EQ(index.Resolve("sheet", dirs, tries, read), &scratch);
    EXPECT_EQ(searches, 256);
    // Missing path remains missing until invalidation, even if a new file arrives.
    const std::vector<std::string> missing{"textures/new.png"};
    EXPECT_FALSE(index.Resolve("missing", dirs, missing, read));
    std::ofstream(dir / "high" / "textures" / "new.png").put('x');
    auto newRead = [&](const std::string&) -> const Texture* {
        return &scratch;
    };
    EXPECT_FALSE(index.Resolve("missing", dirs, missing, newRead));
    index.Clear();
    EXPECT_EQ(index.Resolve("missing", dirs, missing, newRead), &scratch);
}

TEST(TextureStems, TakesImagesAndTextureSets) {
    EXPECT_EQ(texture_stems::EndingLength("stone.png"), 4);
    EXPECT_EQ(texture_stems::EndingLength("a.b.tga"), 4);
    EXPECT_EQ(texture_stems::EndingLength("stone.texture_set.json"), 17);
    for (const char* other : {"stone", "stone.json", "stone.PNG", ".png", ".texture_set.json"})
        EXPECT_EQ(texture_stems::EndingLength(other), 0) << other;
    const std::string dir = "packs/one";
    const std::string found = (fs::path(dir) / "textures" / "a.png").generic_string();
    EXPECT_EQ(found.substr(texture_stems::InsideStart(dir)), "textures/a.png");
    EXPECT_EQ(texture_stems::InsideStart(dir + "/"), texture_stems::InsideStart(dir));
}
