#include "client/screen/screens/title/WorldLibrary.hpp"
#include "client/selftest/Check.hpp"
#include "util/NbtLE.hpp"

#include <chrono>
#include <filesystem>

int main() {
    using namespace perlin;
    namespace fs = std::filesystem;
    selftest::Checker test("flat_world_selftest");
    const auto root =
        fs::temp_directory_path() /
        ("perlin-flat-world-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(root / "Original");
    nbtle::Tag level;
    level.type = nbtle::Compound;
    level.SetString("LevelName", "Original");
    level.fields.push_back({"Generator", {.type = nbtle::Int, .integer = 2}});
    level.fields.push_back({"RandomSeed", {.type = nbtle::Long, .integer = -27}});
    level.SetString(
        "FlatWorldLayers",
        R"({"block_layers":[{"block_name":"minecraft:stone","count":10},{"block_name":"custom:soil","count":1}]})");
    test.Check(nbtle::WriteLevelDat((root / "Original" / "level.dat").string(), level, 10),
               "write source world");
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
                                  }});
    library.Open();
    model.worldSelected = 0;
    model.createFlatLayers = "minecraft:air";
    library.Click(ui::kWorldRecreate);
    test.Check(model.createFlatLayers == "10*minecraft:stone,custom:soil",
               "restore saved layers in editor order");
    library.Click(ui::kCreateCustomize);
    test.Check(screen::FlatPresetIndex(model.flatEdit) == -1, "custom source is not labelled Classic Flat");
    const auto custom = library.Signature();
    library.Click(ui::kFlatPreset);
    test.Check(screen::FlatPresetIndex(model.flatEdit) == 0 && library.Signature() != custom,
               "cycling from custom starts at Classic Flat and redraws");
    library.Click(ui::kFlatCancel);
    library.Click(ui::kCreateDone);
    test.Check(launch.flat && launch.fresh && launch.seedText == "-27" && launch.folder != "Original" &&
                   launch.flatLayers == "minecraft:stone*10,custom:soil*1",
               "round trip Perlite layers into a separate world");
    model.page = ui::TitlePage::Worlds;
    library.Click(ui::kWorldCreate);
    test.Check(model.createFlatLayers == screen::kFlatPresets[0].layers,
               "fresh worlds do not inherit custom layers");
    model.page = ui::TitlePage::Worlds;
    if (!model.worlds.empty())
        model.worlds[0].flatWorldLayers = R"({"block_layers":[{"block_name":"stone","count":1.5}]})";
    model.createFlatLayers = "minecraft:air";
    library.Click(ui::kWorldRecreate);
    test.Check(model.createFlatLayers == screen::kFlatPresets[0].layers,
               "malformed saved layers reset to default");
    for (const auto& preset : screen::kFlatPresets)
        test.Check(!screen::ParseFlatLayers(preset.layers).empty(), "built-in presets remain valid");
    for (const auto* invalid : {"1*stone,2147483647*dirt", "4294967297*dirt", "1*2*stone", "stone\""})
        test.Check(screen::ParseFlatLayers(invalid).empty(), "reject invalid or oversized layers");
    test.Check(screen::ParseFlatLayers("383*stone,dirt").size() == 2, "full height world is valid");
    const auto spaced = screen::ParseFlatLayers(" , bedrock,  2*dirt , , custom:grass ;biome");
    test.Check(screen::ServerFlatLayers(spaced) == "minecraft:bedrock*1,minecraft:dirt*2,custom:grass*1",
               "ignore empty layers, outer spaces and the biome suffix");
    test.Check(screen::ParseFlatLayers("2* dirt").empty(), "reject spaces inside a layer");
    test.Check(screen::ParseFlatLayers("384*stone,dirt").empty(), "reject layers above the height limit");
    test.Check(screen::WorldLibrary::FolderFor(root.string(), "  CoM1. ") == "_CoM1_",
               "escape reserved device names after trimming");
    test.Check(screen::WorldLibrary::FolderFor(root.string(), "A/B:C") == "A_B_C",
               "replace reserved path characters");

    model.page = ui::TitlePage::Worlds;
    library.Click(ui::kWorldCreate);
    model.createCheats = true;
    model.createDifficulty = 1;
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDifficulty);
    library.Click(ui::kCreateCheats);
    library.Click(ui::kCreateDone);
    test.Check(launch.hardcore && launch.gameMode == 0 && !launch.cheats && launch.difficulty == 3,
               "hardcore launches as survival on hard without cheats");
    test.Check(model.createDifficulty == 1 && !model.createCheats, "hardcore ignores disabled controls");
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDone);
    test.Check(!launch.hardcore && launch.gameMode == 1 && launch.cheats && launch.difficulty == 1,
               "creative restores the selected difficulty and enables cheats");
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDone);
    test.Check(launch.gameMode == 2 && !launch.cheats, "adventure follows creative");
    library.Click(ui::kCreateMode);
    library.Click(ui::kCreateDone);
    test.Check(launch.gameMode == 0 && !launch.hardcore, "mode cycle returns to survival");
    if (!model.worlds.empty()) {
        for (int savedMode : {0, 1, 2, 3, 6}) {
            model.page = ui::TitlePage::Worlds;
            model.worldSelected = 0;
            model.worlds.front().gameType = savedMode;
            library.Click(ui::kWorldRecreate);
            library.Click(ui::kCreateDone);
            test.Check(launch.gameMode == (savedMode <= 2 ? savedMode : 0) && !launch.hardcore,
                       "a saved spectator is recreated in survival, never hardcore");
        }
    }
    fs::remove_all(root);
    return test.Finish();
}
