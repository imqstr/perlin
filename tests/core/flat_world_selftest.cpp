#include "client/screen/screens/title/WorldLibrary.hpp"
#include "util/LevelDat.hpp"

#include <gtest/gtest.h>
#include <chrono>
#include <filesystem>

TEST(FlatWorld, RecreatesAndLaunchesWorlds) {
    using namespace perlin;
    namespace fs = std::filesystem;
    const auto root =
        fs::temp_directory_path() /
        ("perlin-flat-world-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "Original");
    nbt::Value level;
    level.SetString("LevelName", "Original");
    level.SetInt("Generator", 2);
    level.SetLong("RandomSeed", -27);
    level.SetString(
        "FlatWorldLayers",
        R"({"block_layers":[{"block_name":"minecraft:stone","count":10},{"block_name":"custom:soil","count":1}]})");
    EXPECT_TRUE(WriteLevelDat(root / "Original" / "level.dat", level, 10)) << "write source world";
    ui::TitleModel model;
    screen::WorldLaunch launch;
    screen::WorldLibrary library({model, [] {}, [](const std::string&) {},
                                  [&](const auto& world) {
                                      launch = world;
                                  },
                                  [&] {
                                      return root.string();
                                  },
                                  [&] {
                                      return root.string();
                                  },
                                  [] {}});
    library.Open();
    model.worldSelected = 0;
    model.createFlatLayers = "minecraft:air";
    library.Click(ui::kWorldRecreate);
    EXPECT_EQ(model.createFlatLayers, "10*minecraft:stone,custom:soil")
        << "restore saved layers in editor order";
    library.Click(ui::kCreateCustomize);
    EXPECT_EQ(screen::FlatPresetIndex(model.flatEdit), -1) << "custom source is not labelled Classic Flat";
    const auto custom = library.Signature();
    library.Click(ui::kFlatPreset);
    EXPECT_EQ(screen::FlatPresetIndex(model.flatEdit), 0)
        << "cycling from custom starts at Classic Flat and redraws";
    EXPECT_NE(library.Signature(), custom);
    library.Click(ui::kFlatCancel);
    library.Click(ui::kCreateDone);
    EXPECT_TRUE(launch.flat) << "round trip Perlite layers into a separate world";
    EXPECT_TRUE(launch.fresh);
    EXPECT_EQ(launch.seedText, "-27");
    EXPECT_NE(launch.folder, "Original");
    EXPECT_EQ(launch.flatLayers, "minecraft:stone*10,custom:soil*1");
    model.page = ui::TitlePage::Worlds;
    library.Click(ui::kWorldCreate);
    EXPECT_EQ(model.createFlatLayers, screen::kFlatPresets[0].layers)
        << "fresh worlds do not inherit custom layers";
    model.page = ui::TitlePage::Worlds;
    if (!model.worlds.empty())
        model.worlds[0].flatWorldLayers = R"({"block_layers":[{"block_name":"stone","count":1.5}]})";
    model.createFlatLayers = "minecraft:air";
    library.Click(ui::kWorldRecreate);
    EXPECT_EQ(model.createFlatLayers, screen::kFlatPresets[0].layers)
        << "malformed saved layers reset to default";
    for (const auto& preset : screen::kFlatPresets)
        EXPECT_FALSE(screen::ParseFlatLayers(preset.layers).empty()) << "built-in presets remain valid";
    for (const auto* invalid : {"1*stone,2147483647*dirt", "4294967297*dirt", "1*2*stone", "stone\""})
        EXPECT_TRUE(screen::ParseFlatLayers(invalid).empty()) << "reject invalid or oversized layers";
    EXPECT_EQ(screen::ParseFlatLayers("383*stone,dirt").size(), 2) << "full height world is valid";

    model.page = ui::TitlePage::Worlds;
    library.Click(ui::kWorldCreate);
    model.createCheats = true;
    model.createDifficulty = 1;
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDifficulty);
    library.Click(ui::kCreateCheats);
    library.Click(ui::kCreateDone);
    EXPECT_TRUE(launch.hardcore) << "hardcore launches as survival on hard without cheats";
    EXPECT_EQ(launch.gameMode, 0);
    EXPECT_FALSE(launch.cheats);
    EXPECT_EQ(launch.difficulty, 3);
    EXPECT_EQ(model.createDifficulty, 1) << "hardcore ignores disabled controls";
    EXPECT_FALSE(model.createCheats);
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDone);
    EXPECT_FALSE(launch.hardcore) << "creative restores the selected difficulty and enables cheats";
    EXPECT_EQ(launch.gameMode, 1);
    EXPECT_TRUE(launch.cheats);
    EXPECT_EQ(launch.difficulty, 1);
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDone);
    EXPECT_EQ(launch.gameMode, 2) << "adventure follows creative";
    EXPECT_FALSE(launch.cheats);
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDone);
    EXPECT_EQ(launch.gameMode, 0) << "mode cycle returns to survival";
    EXPECT_FALSE(launch.hardcore);
    if (!model.worlds.empty()) {
        for (int savedMode : {0, 1, 2, 3, 6}) {
            model.page = ui::TitlePage::Worlds;
            model.worldSelected = 0;
            model.worlds.front().gameType = savedMode;
            library.Click(ui::kWorldRecreate);
            library.Click(ui::kCreateDone);
            EXPECT_EQ(launch.gameMode, (savedMode <= 2 ? savedMode : 0))
                << "a saved spectator is recreated in survival, never hardcore";
            EXPECT_FALSE(launch.hardcore);
        }
    }
    fs::remove_all(root);
}

TEST(FlatWorld, ParsesLayers) {
    using namespace perlin;
    const auto root = std::filesystem::temp_directory_path();
    const auto spaced = screen::ParseFlatLayers(" , bedrock,  2*dirt , , custom:grass ;biome");
    EXPECT_EQ(screen::ServerFlatLayers(spaced), "minecraft:bedrock*1,minecraft:dirt*2,custom:grass*1")
        << "ignore empty layers, outer spaces and the biome suffix";
    EXPECT_TRUE(screen::ParseFlatLayers("2* dirt").empty()) << "reject spaces inside a layer";
    EXPECT_TRUE(screen::ParseFlatLayers("384*stone,dirt").empty()) << "reject layers above the height limit";
    EXPECT_EQ(screen::WorldLibrary::FolderFor(root.string(), "  CoM1. "), "_CoM1_")
        << "escape reserved device names after trimming";
    EXPECT_EQ(screen::WorldLibrary::FolderFor(root.string(), "A/B:C"), "A_B_C")
        << "replace reserved path characters";
}
