#include "SelfTestGlobals.hpp"
#include "TestEnvironment.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/blocks/BlockLibrary.hpp"
#include "client/systems/hand/ItemLook.hpp"
#include "client/systems/multiplayer/CustomBlocks.hpp"

#include <gtest/gtest.h>
#include <fstream>

namespace perlin {
    struct MesherTestAccess {
        static void MakeReady(BlockLibrary& blocks) {
            blocks.ready = true;
        }
    };
}

namespace {
    using namespace perlin;

    // An uncompressed 16x16 image of one colour.
    void WriteImage(const std::filesystem::path& file, char shade) {
        std::filesystem::create_directories(file.parent_path());
        const char header[18] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 16, 0, 16, 0, 32, 8};
        std::ofstream out(file, std::ios::binary);
        out.write(header, sizeof(header));
        for (int i = 0; i < 16 * 16; ++i)
            out.put(shade).put(shade).put(shade).put('\xff');
    }

    void WritePack(const std::filesystem::path& pack) {
        // The side of the cube shares its name with the block, as in many server packs.
        WriteImage(pack / "textures/blocks/cube.tga", 80);
        WriteImage(pack / "textures/blocks/cube_top.tga", 120);
        WriteImage(pack / "textures/items/badge.tga", 40);
        std::filesystem::create_directories(pack / "models");
        std::ofstream(pack / "textures/terrain_texture.json") << R"({"texture_data":{
            "test:side":{"textures":"textures/blocks/cube"},"test:top":{"textures":"textures/blocks/cube_top"}}})";
        std::ofstream(pack / "textures/item_texture.json")
            << R"({"texture_data":{"test:badge":{"textures":"textures/items/badge"}}})";
        std::ofstream(pack / "blocks.json") << R"({
            "test:cube":{"textures":{"up":"test:top","down":"test:top","side":"test:side"}},
            "test:shaped":{"textures":"test:side"},"test:labelled":{"textures":"test:side"}})";
    }
}

namespace perlin::test {
    TEST(ServerBlockItems, ServersTellWhichItemsAreHeldByTheirHandle) {
        const auto item = [](const char* name, std::optional<bool> equipped) {
            std::string nbt{10, 0};
            if (equipped) {
                nbt += std::string{10, 15} + "item_properties" + std::string{1, 13} + "hand_equipped";
                nbt += std::string{static_cast<char>(*equipped), 0};
            }
            nbt += '\0';
            proto::ItemstatesEntry entry;
            entry.name = name;
            entry.nbt.bytes.assign(nbt.begin(), nbt.end());
            return entry;
        };
        std::map<std::string, itemcooldown::Definition, std::less<>> cooldowns;
        ASSERT_EQ(
            RegisterCustomItems({item("test:duel", true), item("test:flat_sword", false),
                                 item("test:plain", std::nullopt), item("test:old_sword", std::nullopt)},
                                cooldowns),
            size_t{4});
        const ui::UiAssets assets;
        const auto grip = [&assets](const char* name) {
            return hand::itemLook(name, 0, assets.HandEquipped(name)).grip;
        };
        EXPECT_EQ(grip("test:duel"), HeldGrip::Tool) << "the server says so, whatever the name is";
        EXPECT_TRUE(hand::itemLook("test:duel", 0, assets.HandEquipped("test:duel")).tool);
        EXPECT_EQ(grip("test:flat_sword"), HeldGrip::Flat);
        EXPECT_EQ(grip("test:plain"), HeldGrip::Flat);
        EXPECT_EQ(grip("test:old_sword"), HeldGrip::Tool) << "the name decides when the server says nothing";
        ServerBlocks::Instance().ClearItems();
    }

    TEST(ServerBlockItems, BlocksWithoutGeometryAreCubes) {
        TempDataDir data;
        const auto pack = data.Path() / "pack";
        WritePack(pack);
        G().serverPacks.AddDirectory(pack.string());

        auto& definitions = G().serverBlocks;
        const std::vector<CustomBlockDef> defs{
            {.name = "test:cube", .json = R"({"components":{}})"},
            {.name = "test:labelled", .json = R"({"components":{}})"},
            {.name = "test:shaped",
             .json = R"({"components":{"minecraft:geometry":"minecraft:geometry.full_block",
                             "minecraft:material_instances":{"*":{"texture":"test:side"}}}})"}};
        definitions.Replace(defs, {});
        CustomItemDef labelled;
        labelled.name = "test:labelled";
        labelled.icon = "test:badge";
        definitions.SetItem(std::move(labelled));

        BlockLibrary blocks;
        MesherTestAccess::MakeReady(blocks);
        ui::UiAssets assets;
        assets.Configure(data.Path().string(), &blocks);
        EXPECT_TRUE(assets.BlocksReady("minecraft:stone"))
            << "a server block's item waits for the server's blocks";
        EXPECT_FALSE(assets.BlocksReady("test:cube;0"))
            << "a server block's item waits for the server's blocks";
        assets.Item("test:cube");

        blocks.ApplyCustom(data.Path().string(), 0);
        EXPECT_TRUE(assets.BlocksReady("test:cube;0")) << "the server's blocks are built";
        const auto* icon = assets.Item("test:cube");
        ASSERT_TRUE(icon) << "a server block without geometry has a cube icon with its own faces";
        EXPECT_TRUE(icon->block);
        EXPECT_NE(icon->top, icon->left);

        const auto faces = [&](const char* name) {
            std::vector<attachable::Quad> quads;
            Texture atlas;
            assets.ItemMesh({.name = name, .count = 1}, true, quads, atlas);
            return quads.size();
        };
        EXPECT_EQ(faces("test:cube"), size_t{6}) << "a server block without geometry is a cube in the hand";
        EXPECT_EQ(faces("test:shaped"), size_t{6}) << "a server block with geometry is drawn from it";
        EXPECT_FALSE(blocks.LookByName("test:shaped")->carriedFaces[0])
            << "a server block with geometry is not replaced by a cube";
        const auto* label = assets.Item("test:labelled");
        EXPECT_EQ(faces("test:labelled"), 0) << "an item's own icon wins";
        ASSERT_TRUE(label);
        EXPECT_FALSE(label->block);

        definitions.Replace(defs, {});
        EXPECT_FALSE(definitions.Pending()) << "a server that defines the same blocks again keeps them built";
        definitions.Replace({defs[0]}, {});
        EXPECT_TRUE(definitions.Pending()) << "other definitions are built again";
        EXPECT_FALSE(definitions.MiningHardness("test:shaped")) << "a block of the last server is gone";
    }

    TEST(BlockGeometry, OnlyChangedBlocksAreBakedAgain) {
        const std::string cube = R"({"components":{"minecraft:geometry":"minecraft:geometry.full_block",
            "minecraft:material_instances":{"*":{"texture":"test"}}}})";
        int tile = 1;
        const auto fetch = [&](const std::string&, const std::string&) {
            return tile;
        };
        const auto stays = G().blockRegistry.Intern("test:stays", {});
        const auto changes = G().blockRegistry.Intern("test:changes", {});
        const auto later = G().blockRegistry.Intern("test:later", {});

        TempDataDir pack;
        std::filesystem::create_directories(pack.Path() / "models");
        const std::vector<std::string> packs{pack.Path().string()};
        BlockGeometry geometry;
        geometry.AddCustom("test:stays", cube, packs, "", fetch);
        geometry.AddCustom("test:changes", cube, packs, "", fetch);
        geometry.CutCustomSheets("", fetch);
        const ModelEntry* kept = geometry.Find(stays);
        ASSERT_TRUE(kept);
        ASSERT_TRUE(geometry.Find(changes));
        EXPECT_FALSE(geometry.Find(later));

        tile = 2;
        geometry.AddCustom("test:changes", cube, packs, "", fetch);
        geometry.AddCustom("test:later", cube, packs, "", fetch);
        geometry.CutCustomSheets("", fetch);
        EXPECT_EQ(geometry.Find(stays), kept);
        ASSERT_TRUE(geometry.Find(changes));
        EXPECT_EQ(geometry.Find(changes)->quads.front().tile, 2);
        EXPECT_TRUE(geometry.Find(later)) << "a block that had no model before gets one";

        geometry.AddCustom("test:changes", R"({"components":{}})", packs, "", fetch);
        EXPECT_FALSE(geometry.Find(changes));
    }
}
