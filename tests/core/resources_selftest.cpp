#include "ResourceFixture.hpp"
#include "../support/TempDirectory.hpp"
#include "util/EnvVar.hpp"
#include "client/platform/EmbeddedProvider.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"
#include "../support/TestData.hpp"

#include "../support/SavedEnvironment.hpp"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

TEST(Resources, LaterSourcesOverrideTheEmbeddedFiles) {
    const fs::path root = perlin::test::sourcePath("resources");
    std::vector<fs::path> files;
    for (const auto& e : fs::recursive_directory_iterator(root))
        if (e.is_regular_file())
            files.push_back(e.path());
    EXPECT_GT(files.size(), 10) << "resource tree has files";

    const fs::path previousDirectory = fs::current_path();
    const perlin::test::TempDirectory temporary;
    const perlin::test::SavedEnvironment environment{"PERLIN_DATA_DIR", "PERLIN_RESOURCES"};
    const auto& work = temporary.Path();
    fs::create_directories(work / "data");
    fs::create_directories(work / "cwd");
    fs::current_path(work / "cwd");
    perlin::env::Set("PERLIN_DATA_DIR", (work / "data").string().c_str());
    perlin::env::Unset("PERLIN_RESOURCES");

    std::string out;
    EXPECT_FALSE(perlin::resources::Read("ui/defaults/ui_screen_defaults.json", out))
        << "no provider and no disk: nothing found";

    perlin::RegisterEmbeddedResources();
    for (const fs::path& file : files) {
        const std::string rel = fs::relative(file, root).generic_string();
        std::string embedded;
        EXPECT_TRUE(perlin::resources::Read(rel, embedded))
            << "embedded copy of " + rel + " matches the file";
        EXPECT_EQ(embedded, perlin::test::ReadResourceFixture(file))
            << "embedded copy of " + rel + " matches the file";
    }

    for (const char* legacy :
         {"ui_screen_defaults.json", "block_states.json", "perlin_icon.png", "light.json"}) {
        std::string flat;
        EXPECT_FALSE(perlin::resources::Read(legacy, flat))
            << std::string("flat legacy name is gone: ") + legacy;
    }

    for (const char* name :
         {perlin::resources::path::kBlockStates, perlin::resources::path::kBlockVersions,
          perlin::resources::path::kBlockDestroy, perlin::resources::path::kBlockModels,
          perlin::resources::path::kBlockPhysics, perlin::resources::path::kBlockSelection,
          perlin::resources::path::kBlockDefaults, perlin::resources::path::kBlockShapes,
          perlin::resources::path::kExtraItems, perlin::resources::path::kItemDisplay,
          perlin::resources::path::kItemNames, perlin::resources::path::kLight,
          perlin::resources::path::kAppIcon, perlin::resources::path::kBadge,
          perlin::resources::path::kControlPage, perlin::resources::path::kUiScreenDefaults,
          perlin::resources::path::kJavaHudOverrides}) {
        EXPECT_FALSE(perlin::resources::ReadRequiredText(name).empty())
            << std::string("named resource is readable: ") + name;
        EXPECT_TRUE(fs::is_regular_file(root / name)) << std::string("named resource is on disk: ") + name;
    }

    fs::create_directories(work / "data" / "assets" / "ui" / "defaults");
    std::ofstream(work / "data" / "assets" / "ui" / "defaults" / "ui_screen_defaults.json")
        << "user override";
    EXPECT_EQ(perlin::resources::ReadText("ui/defaults/ui_screen_defaults.json"), "user override")
        << "DataDir/assets overrides the embedded resource at the same relative path";

    fs::create_directories(work / "other" / "ui" / "defaults");
    std::ofstream(work / "other" / "ui" / "defaults" / "ui_screen_defaults.json") << "env override";
    perlin::env::Set("PERLIN_RESOURCES", (work / "other").string().c_str());
    EXPECT_EQ(perlin::resources::ReadText("ui/defaults/ui_screen_defaults.json"), "env override")
        << "PERLIN_RESOURCES wins over the data dir and the embedded copy";
    EXPECT_NE(perlin::resources::ReadText("ui/defaults/java_hud_overrides.json"), "")
        << "files missing from PERLIN_RESOURCES fall through to the next source";

    std::string none;
    EXPECT_FALSE(perlin::resources::Read(std::string("ui/defaults/") + "does_not_exist.json", none))
        << "unknown resource is reported missing";

    fs::current_path(previousDirectory);
}
