#include "SelfTestGlobals.hpp"
#include "TestEnvironment.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "world/item/Potions.hpp"

#include <gtest/gtest.h>
#include <fstream>

namespace {
    // An uncompressed 1x1 image of one shade.
    void WritePixel(const std::filesystem::path& file, char shade) {
        std::filesystem::create_directories(file.parent_path());
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8};
        std::ofstream out(file, std::ios::binary);
        out.write(header, sizeof(header));
        out.put(shade).put(shade).put(shade).put('\xff');
    }

    // A pack whose picture number N has the shade N + 1.
    void WriteList(const std::filesystem::path& pack, std::ostream& table, const char* name, int count) {
        table << '"' << name << R"(":{"textures":[)";
        for (int i = 0; i < count; i++) {
            const std::string path = std::string("textures/items/") + name + "_" + std::to_string(i);
            WritePixel(pack / (path + ".tga"), static_cast<char>(i + 1));
            table << (i ? "," : "") << '"' << path << '"';
        }
        table << "]}";
    }
}

namespace perlin::test {
    TEST(PotionLook, EveryKindHasItsPicture) {
        TempDataDir data;
        const auto pack = data.Path() / "pack";
        std::filesystem::create_directories(pack / "textures");
        std::ofstream table(pack / "textures/item_texture.json");
        table << R"({"texture_data":{)";
        WriteList(pack, table, "potion_bottle_drinkable", 32);
        WriteList(pack, table << ",", "potion_bottle_splash", 31);
        WriteList(pack, table << ",", "potion_bottle_lingering", 22);
        WriteList(pack, table << ",", "tipped_arrow", 22);
        table << "}}";
        table.close();
        G().serverPacks.AddDirectory(pack.string());

        BlockLibrary blocks;
        ui::UiAssets assets;
        assets.Configure(data.Path().string(), &blocks);
        const auto picture = [&](const char* key) {
            const auto* icon = assets.Item(key);
            return icon && icon->ok ? icon->rgba[0] - 1 : -1;
        };
        EXPECT_EQ(picture("minecraft:splash_potion;0"), 0) << "a water bottle keeps the plain picture";
        EXPECT_EQ(picture("minecraft:splash_potion;21"), 6) << "healing";
        EXPECT_EQ(picture("minecraft:splash_potion;22"), 6) << "healing II";
        EXPECT_EQ(picture("minecraft:splash_potion;37"), 24) << "the turtle master";
        EXPECT_EQ(picture("minecraft:potion;14"), 1) << "swiftness";
        EXPECT_EQ(picture("minecraft:potion;17"), 2) << "slowness";
        EXPECT_EQ(picture("minecraft:potion;40"), 26) << "slow falling";
        EXPECT_EQ(picture("minecraft:lingering_potion;25"), 13) << "poison";
        EXPECT_EQ(picture("minecraft:arrow;32"), 3) << "an arrow of strength";
        EXPECT_EQ(picture("minecraft:potion;8229"), 6) << "healing on Java 1.8";
    }

    TEST(PotionLook, ThrownPotionsKnowTheirKind) {
        entity::EntityTracker tracker;
        tracker.AddEntity(7, 7, "minecraft:splash_potion", {}, 0, 0, 0, 0, 1, 0, 0, 0);
        tracker.SetPotion(7, 21);
        entity::Entity potion;
        ASSERT_TRUE(tracker.Find(7, potion));
        EXPECT_EQ(potion.variant, 5);
    }

    TEST(UiAssets, WhiteIsAPlainFill) {
        TempDataDir data;
        const auto root = data.Path() / "vanilla/textures/ui";
        WritePixel(root / "white.tga", 1);
        WritePixel(root / "white_background.tga", '\xff');
        std::ofstream(root / "Black.json") << R"({"nineslice_size":1,"base_size":[2,2]})";

        BlockLibrary blocks;
        ui::UiAssets assets;
        assets.Configure((data.Path() / "vanilla").string(), &blocks);
        Texture fill;
        ASSERT_TRUE(assets.Image("textures/ui/White", fill));
        EXPECT_EQ(fill.pixels[0], 255);
        EXPECT_TRUE(assets.Sidecar("textures/ui/White").nine) << "a bar is stretched, not a centred square";
        ASSERT_TRUE(assets.Image("textures/ui/white", fill));
        EXPECT_EQ(fill.pixels[0], 1) << "the bordered icon keeps its own name";
    }
}
