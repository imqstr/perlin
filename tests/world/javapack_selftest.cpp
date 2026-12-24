#include "client/systems/resources/JavaPack.hpp"
#include "client/systems/resources/PackRoots.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "client/systems/resources/TexturePack.hpp"

#include "../support/TempDirectory.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <miniz.h>

#include <cstdio>
#include <filesystem>

using namespace perlin;
namespace fs = std::filesystem;

namespace {
    struct Image {
        int w, h;
        std::vector<unsigned char> px;
        Image(int w, int h) : w(w), h(h), px(static_cast<size_t>(w) * h * 4, 0) {}
        void fill(int x, int y, int rw, int rh, unsigned r, unsigned g, unsigned b) {
            for (int j = y; j < y + rh; j++)
                for (int i = x; i < x + rw; i++) {
                    unsigned char* p = &px[(static_cast<size_t>(j) * w + i) * 4];
                    p[0] = static_cast<unsigned char>(r), p[1] = static_cast<unsigned char>(g),
                    p[2] = static_cast<unsigned char>(b), p[3] = 255;
                }
        }
        std::string png() const {
            size_t len = 0;
            void* data = tdefl_write_image_to_png_file_in_memory(px.data(), w, h, 4, &len);
            std::string out(static_cast<const char*>(data), len);
            mz_free(data);
            return out;
        }
    };

    void WriteFile(const fs::path& p, const std::string& bytes) {
        fs::create_directories(p.parent_path());
        FILE* f = fopen(p.string().c_str(), "wb");
        fwrite(bytes.data(), 1, bytes.size(), f);
        fclose(f);
    }

    bool Pixel(const Texture& t, int x, int y, unsigned r, unsigned g, unsigned b) {
        const unsigned char* p = &t.pixels[(static_cast<size_t>(y) * t.width + x) * 4];
        return p[0] == r && p[1] == g && p[2] == b;
    }
}

class JavaPackTest : public testing::Test {
protected:
    void SetUp() override {
        widgets.fill(0, 0, 182, 22, 0, 0, 0);
        widgets.fill(1, 0, 20, 22, 0, 200, 0);
        widgets.fill(61, 0, 20, 22, 200, 0, 0);
        widgets.fill(0, 22, 24, 24, 0, 0, 200);
        Image icons(256, 256);
        icons.fill(36, 94, 16, 4, 10, 20, 30);
        icons.fill(52, 94, 16, 4, 40, 50, 60);
        icons.fill(68, 94, 16, 16, 70, 80, 90);
        icons.fill(52, 0, 9, 9, 250, 10, 10);
        icons.fill(16, 27, 9, 9, 250, 250, 10);
        icons.fill(0, 69, 182, 5, 10, 250, 10);
        oak.fill(0, 0, 16, 16, 150, 100, 50);
        stone.fill(0, 0, 32, 32, 120, 120, 120);

        Image grassSide(16, 16);
        grassSide.fill(0, 0, 16, 16, 121, 85, 58);
        Image grassOverlay(32, 32);
        grassOverlay.fill(0, 0, 32, 6, 169, 169, 169);

        files = {{"assets/minecraft/textures/gui/widgets.png", widgets.png()},
                 {"assets/minecraft/textures/entity/shield_base_nopattern.png", oak.png()},
                 {"assets/minecraft/textures/gui/icons.png", icons.png()},
                 {"assets/minecraft/textures/block/oak_planks.png", oak.png()},
                 {"assets/minecraft/textures/blocks/stone.png", stone.png()},
                 {"assets/minecraft/textures/block/grass_block_side.png", grassSide.png()},
                 {"assets/minecraft/textures/block/grass_block_side_overlay.png", grassOverlay.png()},
                 {"pack.mcmeta", "{\"pack\":{\"pack_format\":1,\"description\":\"x\"}}"}};

        zipPack("Java.zip", "My Pack/");
        for (const auto& [name, bytes] : files)
            WriteFile(tmp / "packs/JavaFolder" / name, bytes);
    }
    void TearDown() override {
        pack.SetServerOverlay({});
        pack.Close();
    }
    void zipPack(const char* file, const std::string& folder) {
        fs::create_directories(tmp / "packs");
        mz_zip_archive zip{};
        ASSERT_TRUE(mz_zip_writer_init_file(&zip, (tmp / "packs" / file).string().c_str(), 0));
        for (const auto& [name, bytes] : files)
            EXPECT_TRUE(mz_zip_writer_add_mem(&zip, (folder + name).c_str(), bytes.data(), bytes.size(),
                                              MZ_DEFAULT_LEVEL));
        EXPECT_TRUE(mz_zip_writer_finalize_archive(&zip));
        EXPECT_TRUE(mz_zip_writer_end(&zip));
    }

    const perlin::test::TempDirectory temporary;
    const fs::path& tmp = temporary.Path();
    TexturePack& pack = TexturePack::Instance();
    Image widgets{256, 256}, oak{16, 16}, stone{32, 32};
    std::vector<std::pair<std::string, std::string>> files;
};

TEST(JavaPack, KnowsBothTextureNames) {
    const auto planks = javapack::Sources("textures/blocks/planks_big_oak.png");
    bool legacy = false, modern = false;
    for (const auto& s : planks) {
        legacy |= s.path == "textures/blocks/planks_big_oak.png";
        modern |= s.path == "textures/block/dark_oak_planks.png";
    }
    EXPECT_TRUE(legacy);
    EXPECT_TRUE(modern);
    bool wool = false, dye = false, gold = false, sheet = false;
    for (const auto& s : javapack::Sources("textures/blocks/wool_colored_silver"))
        wool |= s.path == "textures/block/light_gray_wool.png";
    for (const auto& s : javapack::Sources("textures/items/dye_powder_blue"))
        dye |= s.path == "textures/item/blue_dye.png";
    for (const auto& s : javapack::Sources("textures/items/gold_pickaxe"))
        gold |= s.path == "textures/item/golden_pickaxe.png";
    for (const auto& s : javapack::Sources("textures/ui/heart"))
        sheet |= s.path == "textures/gui/icons.png" && !s.Whole();
    EXPECT_TRUE(wool);
    EXPECT_TRUE(dye);
    EXPECT_TRUE(gold);
    EXPECT_TRUE(sheet);
    EXPECT_TRUE(javapack::Sources("textures/entity/unknown_thing").empty());
}

TEST_F(JavaPackTest, ServerOverlayStaysUnderThePacks) {
    std::string error;
    pack.SetServerOverlay((tmp / "packs/Java.zip").string());
    EXPECT_FALSE(pack.ServerOverlayLoaded());
    EXPECT_TRUE(pack.OpenStack((tmp / "packs").string(), {}, error));
    EXPECT_TRUE(pack.ServerOverlayLoaded());
    Texture loaded;
    EXPECT_TRUE(pack.Load("textures/blocks/stone.png", loaded));
    EXPECT_EQ(loaded.width, 32);

    pack.SetServerOverlay((tmp / "packs/missing.zip").string());
    EXPECT_TRUE(pack.OpenStack((tmp / "packs").string(), {"JavaFolder"}, error));
    EXPECT_FALSE(pack.ServerOverlayLoaded());
    EXPECT_FALSE(error.empty());
    pack.SetServerOverlay({});
    pack.Close();
    EXPECT_FALSE(pack.ServerOverlayLoaded());
}

TEST_F(JavaPackTest, MapsJavaTextures) {
    for (const char* name : {"Java.zip", "JavaFolder"}) {
        std::string error;
        EXPECT_TRUE(pack.Open((tmp / "packs").string(), name, error));
        Texture t;
        EXPECT_TRUE(pack.Load("textures/entity/shield.png", t));
        EXPECT_TRUE(Pixel(t, 3, 3, 150, 100, 50));
        EXPECT_TRUE(pack.Load("textures/ui/attack_track.png", t));
        EXPECT_EQ(t.width, 16);
        EXPECT_EQ(t.height, 4);
        EXPECT_TRUE(Pixel(t, 0, 0, 10, 20, 30));
        EXPECT_TRUE(pack.Load("textures/ui/attack_fill.png", t));
        EXPECT_TRUE(Pixel(t, 15, 3, 40, 50, 60));
        TexturePack::Match cross{};
        EXPECT_TRUE(pack.LoadCandidates({"textures/ui/cross_hair.png"}, t, &cross));
        EXPECT_EQ(t.width, 15);
        EXPECT_EQ(t.height, 15);
        EXPECT_TRUE(cross.java);
        EXPECT_TRUE(pack.Load("textures/ui/attack_ready.png", t));
        EXPECT_EQ(t.height, 16);
        EXPECT_TRUE(Pixel(t, 15, 15, 70, 80, 90));
        EXPECT_TRUE(pack.Load("textures/blocks/planks_oak.png", t));
        EXPECT_EQ(t.width, 16);
        EXPECT_TRUE(Pixel(t, 3, 3, 150, 100, 50));
        EXPECT_TRUE(pack.Load("textures/blocks/stone.png", t));
        EXPECT_EQ(t.width, 32);
        EXPECT_TRUE(pack.Load("textures/ui/hotbar_0.png", t));
        EXPECT_EQ(t.width, 20);
        EXPECT_EQ(t.height, 22);
        EXPECT_TRUE(Pixel(t, 5, 5, 0, 200, 0));
        EXPECT_TRUE(pack.Load("textures/ui/hotbar_3.png", t));
        EXPECT_EQ(t.width, 20);
        EXPECT_EQ(t.height, 22);
        EXPECT_TRUE(Pixel(t, 5, 5, 200, 0, 0));
        EXPECT_TRUE(pack.Load("textures/ui/selected_hotbar_slot.png", t));
        EXPECT_EQ(t.width, 24);
        EXPECT_EQ(t.height, 24);
        EXPECT_TRUE(Pixel(t, 10, 10, 0, 0, 200));
        EXPECT_TRUE(pack.Load("textures/ui/heart.png", t));
        EXPECT_EQ(t.width, 9);
        EXPECT_EQ(t.height, 9);
        EXPECT_TRUE(Pixel(t, 4, 4, 250, 10, 10));
        EXPECT_TRUE(pack.Load("textures/ui/hunger_background.png", t));
        EXPECT_EQ(t.width, 9);
        EXPECT_TRUE(Pixel(t, 0, 0, 250, 250, 10));
        EXPECT_TRUE(pack.Load("textures/ui/experience_bar_full.png", t));
        EXPECT_EQ(t.width, 182);
        EXPECT_EQ(t.height, 5);
        EXPECT_TRUE(!pack.Load("textures/ui/armor_full.png", t) || t.width == 9);
        EXPECT_TRUE(pack.Has("textures/ui/heart.png"));
        EXPECT_FALSE(pack.Has("textures/blocks/not_there.png"));
        EXPECT_FALSE(pack.Load("textures/blocks/not_there.png", t));
        const auto grass =
            pack.LoadJavaGrassLayers({"textures/blocks/grass_side.tga", "textures/blocks/grass_side.png"});
        EXPECT_TRUE(grass.baseIsJava);
        EXPECT_EQ(grass.overlay.width, 32);
        EXPECT_EQ(grass.overlay.height, 32);
        if (grass.overlay.pixels.size() == 32 * 32 * 4) {
            EXPECT_TRUE(Pixel(grass.overlay, 0, 0, 169, 169, 169));
            EXPECT_EQ(grass.overlay.pixels[3], 255);
            EXPECT_EQ(grass.overlay.pixels.back(), 0);
        }
    }
}

TEST_F(JavaPackTest, FindsThePackInsideAFolder) {
    const std::string midnight = "\xC2\xA7"
                                 "9midnight [16x]/";
    files.emplace_back("assets/realms/textures/gui/x.png", oak.png());
    std::ranges::rotate(files, files.end() - 1);
    zipPack("Realms.zip", midnight);
    std::string error;
    EXPECT_TRUE(pack.Open((tmp / "packs").string(), "Realms.zip", error));
    Texture t;
    EXPECT_TRUE(pack.Load("textures/ui/hotbar_3.png", t));
    EXPECT_EQ(t.width, 20);
    EXPECT_TRUE(pack.Load("textures/blocks/planks_oak.png", t));
    EXPECT_EQ(t.width, 16);
}

TEST_F(JavaPackTest, SlicesHighResolutionSheets) {
    Image big(512, 512);
    big.fill(122, 0, 40, 44, 7, 8, 9);
    WriteFile(tmp / "packs/Big/assets/minecraft/textures/gui/widgets.png", big.png());
    WriteFile(tmp / "packs/Big/pack.mcmeta", "{}");
    std::string error;
    EXPECT_TRUE(pack.Open((tmp / "packs").string(), "Big", error));
    Texture t;
    EXPECT_TRUE(pack.Load("textures/ui/hotbar_3.png", t));
    EXPECT_EQ(t.width, 40);
    EXPECT_EQ(t.height, 44);
    EXPECT_TRUE(Pixel(t, 20, 20, 7, 8, 9));
}

TEST_F(JavaPackTest, PicturesComeFromTheSheetOfTheOpenPack) {
    Image icons(256, 256);
    icons.fill(52, 0, 9, 9, 1, 2, 3);
    WriteFile(tmp / "packs/Other/assets/minecraft/textures/gui/icons.png", icons.png());
    const auto heart = [&](unsigned r, unsigned g, unsigned b) {
        Texture t;
        EXPECT_TRUE(pack.Load("textures/ui/heart.png", t));
        EXPECT_EQ(t.width, 9);
        EXPECT_TRUE(Pixel(t, 4, 4, r, g, b));
    };
    std::string error;
    EXPECT_TRUE(pack.Open((tmp / "packs").string(), "Java.zip", error));
    heart(250, 10, 10);
    Texture t;
    EXPECT_TRUE(pack.Load("textures/ui/hotbar_3.png", t));
    EXPECT_TRUE(Pixel(t, 5, 5, 200, 0, 0));
    heart(250, 10, 10);
    for (int i = 0; i < 300; i++)
        EXPECT_TRUE(pack.Load("textures/blocks/stone.png", t));
    heart(250, 10, 10);
    EXPECT_TRUE(pack.Open((tmp / "packs").string(), "Other", error));
    heart(1, 2, 3);
    EXPECT_TRUE(pack.OpenStack((tmp / "packs").string(), {"Java.zip", "Other"}, error));
    heart(250, 10, 10);
}

TEST(JavaPack, ReadsASheetOnceForAllItsPieces) {
    int reads = 0;
    Texture tabs;
    EXPECT_TRUE(javapack::Compose(
        "textures/ui/screen_creative_tabs.png",
        [&](const std::string&, Texture& sheet) {
            reads++;
            sheet = {256, 256, std::vector<unsigned char>(256 * 256 * 4, 77)};
            return true;
        },
        tabs));
    EXPECT_EQ(reads, 1);
    EXPECT_EQ(tabs.width, 26 * 7);
    EXPECT_EQ(tabs.height, 32 * 4);
    EXPECT_TRUE(Pixel(tabs, 26 * 7 - 1, 32 * 4 - 1, 77, 77, 77));
}

TEST_F(JavaPackTest, HybridPacksUseBothLayouts) {
    const auto roots = packroots::Discover(
        {"manifest.json", "textures/blocks/stone.png", "assets/minecraft/textures/block/oak_planks.png",
         "assets/uidx/textures/gui/container/generic_54.png", "../textures/blocks/stone.png"});
    ASSERT_EQ(roots.size(), 3);
    EXPECT_TRUE(roots[0].prefix.empty());
    EXPECT_FALSE(roots[0].java);
    EXPECT_EQ(roots[1].prefix, "assets/minecraft/");
    EXPECT_TRUE(roots[1].java);
    EXPECT_EQ(roots[2].prefix, "assets/uidx/");
    EXPECT_TRUE(roots[2].java);
    const std::string hybrid[][2] = {{"manifest.json", "{}"},
                                     {"textures/blocks/Stone.PNG", stone.png()},
                                     {"assets/minecraft/textures/block/anvil_top.png", oak.png()},
                                     {"assets/minecraft/textures/block/stone.png", oak.png()},
                                     {"assets/uidx/textures/gui/container/generic_54.png", widgets.png()}};
    mz_zip_archive zip{};
    EXPECT_TRUE(mz_zip_writer_init_file(&zip, (tmp / "packs/#hybrid.mcpack").string().c_str(), 0));
    for (const auto& f : hybrid) {
        WriteFile(tmp / "packs/HybridFolder" / f[0], f[1]);
        EXPECT_TRUE(mz_zip_writer_add_mem(&zip, f[0].c_str(), f[1].data(), f[1].size(), MZ_DEFAULT_LEVEL));
    }
    EXPECT_TRUE(mz_zip_writer_finalize_archive(&zip));
    EXPECT_TRUE(mz_zip_writer_end(&zip));
    for (const char* name : {"#hybrid.mcpack", "HybridFolder"}) {
        std::string error;
        EXPECT_TRUE(pack.Open((tmp / "packs").string(), name, error));
        EXPECT_EQ(pack.LayerCount(), 3);
        Texture t;
        EXPECT_TRUE(pack.Load("textures/blocks/stone.png", t));
        EXPECT_EQ(t.width, 32);
        EXPECT_TRUE(pack.Load("textures/blocks/anvil_top_damaged_0.png", t));
        EXPECT_TRUE(Pixel(t, 3, 3, 150, 100, 50));
        EXPECT_TRUE(pack.Load("textures/gui/container/generic_54.png", t));
        EXPECT_EQ(t.width, 256);
        EXPECT_TRUE(pack.Has("textures/blocks/anvil_top_damaged_0.png"));
    }
    // An exact PNG in the high priority pack beats a lower-priority
    // matching path/extension, even when the caller prefers that extension.
    WriteFile(tmp / "packs/Low/textures/blocks/stone.tga", oak.png());
    WriteFile(tmp / "packs/Low/textures/ui/cross_hair.png", oak.png());
    std::string error;
    EXPECT_TRUE(pack.OpenStack((tmp / "packs").string(), {"#hybrid.mcpack", "Low"}, error));
    Texture t;
    EXPECT_TRUE(pack.LoadCandidates({"textures/blocks/stone.tga", "textures/blocks/stone.png"}, t));
    EXPECT_EQ(t.width, 32);
    TexturePack::Match cross{};
    EXPECT_TRUE(pack.LoadCandidates({"textures/ui/cross_hair.png"}, t, &cross));
    EXPECT_EQ(t.width, 16);
    EXPECT_FALSE(cross.java);
}
