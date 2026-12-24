#include "client/screen/screens/pause/PauseScreen.hpp"
#include "client/screen/screens/title/TitleScreen.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "util/FileIo.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>

namespace {
    using namespace perlin;

    TEST(ExperimentMenus, TitleAndPauseExposeTheRightActions) {
        const bool enabled = ui::UiExperiments();
        ui::TitleModel model;
        model.page = ui::TitlePage::Main;
        model.accountUser = "Alex";
        ui::PauseScreenText t;
        t.showJavaStats = true;
        t.showReplay = true;
        for (auto [width, height] : {std::pair{320, 240}, {427, 240}, {640, 360}, {854, 480}}) {
            const auto title = ui::BuildTitleScene(model, width, height);
            EXPECT_EQ(ui::SceneHasId(title, ui::kTitleReport), enabled);
            EXPECT_EQ(ui::SceneHasId(title, ui::kTitleScreenshots), enabled);
            EXPECT_TRUE(ui::SceneHasId(title, ui::kTitleWardrobe));
            const auto menu = ui::BuildPauseScreen(t, width, height);
            EXPECT_EQ(ui::SceneHasId(menu, ui::kPauseScreenshotId), enabled);
            EXPECT_EQ(ui::SceneHasId(menu, ui::kPauseReportId), enabled);
            EXPECT_EQ(ui::SceneHasId(menu, ui::kPauseWorldId), !enabled);
            if (!enabled)
                continue;
            const auto& nodes = menu.scene.nodes;
            const auto get = [&](const char* id) {
                return std::ranges::find(nodes, id, &ui::SceneNode::id);
            };
            for (const char* id : {"options", "players", "mods", "replaystart", "replaystop", "quit",
                                   "report", "screenshot", "wardrobe"})
                ASSERT_NE(get(id), nodes.end());
            EXPECT_EQ(get("options")->y, get("players")->y);
            EXPECT_EQ(get("replaystart")->y, get("replaystop")->y);
            EXPECT_EQ(get("mods")->w, get("quit")->w);
            EXPECT_EQ(get("quit")->y + 24, get("screenshot")->y);
            EXPECT_TRUE(get("replaystop")->cls.contains("off"));
            EXPECT_FALSE(get("replaystart")->cls.contains("off"));
            for (const auto& n : nodes) {
                if (n.kind != ui::SceneNode::Button)
                    continue;
                EXPECT_GE(n.x, 0);
                EXPECT_GE(n.y, 0);
                EXPECT_LE(n.x + n.w, width);
                EXPECT_LE(n.y + n.h, height);
            }
        }
    }

    TEST(ExperimentMenus, ReportUsesTheTwoEmbeddedIconsOnlyInPanelMode) {
        using namespace screen::report_form;
        const auto layout = Arrange(427, 240, {}, false);
        Form form;
        for (bool panel : {false, true}) {
            const auto doc = form.Draw(layout, {}, 427, 240, panel, false);
            int icons = 0;
            for (const auto& n : doc.scene.nodes)
                if (n.src == "mcres:ui/menus/bug.png" || n.src == "mcres:ui/menus/idea.png") {
                    EXPECT_EQ(n.w, 12);
                    EXPECT_EQ(n.h, 12);
                    ++icons;
                }
            EXPECT_EQ(icons, panel ? 2 : 0);
        }
    }

    TEST(ExperimentMenus, CatalogPreservesOriginalsFavoritesAndFilters) {
        namespace fs = std::filesystem;
        const auto root =
            fs::temp_directory_path() /
            ("perlin-gallery-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        ASSERT_TRUE(fs::create_directory(root));
        struct Cleanup {
            fs::path path;
            ~Cleanup() {
                std::error_code ec;
                fs::remove_all(path, ec);
            }
        } cleanup{root};
        screen::screenshots::Catalog c;
        c.Scan(root / "screenshots");
        EXPECT_TRUE(c.filtered.empty());
        ASSERT_TRUE(file::Write(root / "lake.BMP", "original"));
        ASSERT_TRUE(c.Import(root / "lake.BMP"));
        ASSERT_TRUE(file::Write(root / "lake.BMP", "second"));
        ASSERT_TRUE(c.Import(root / "lake.BMP"));
        EXPECT_EQ(file::Read(root / "screenshots" / "lake.BMP"), "original");
        EXPECT_EQ(file::Read(root / "screenshots" / "lake_1.BMP"), "second");
        ASSERT_TRUE(file::Write(root / "screenshots" / "ignore.txt", "ignore"));
        c.Scan(root / "screenshots");
        ASSERT_EQ(c.filtered.size(), 2u);
        const auto now = std::time(nullptr);
        char today[16]{};
        std::strftime(today, sizeof(today), "%Y-%m-%d", std::localtime(&now));
        EXPECT_EQ(c.shots[0].day, today);
        c.Toggle(0);
        c.Scan(root / "screenshots");
        c.onlyFavorites = true;
        c.Filter();
        EXPECT_EQ(c.filtered.size(), 1u);
        c.onlyFavorites = false;
        c.search = "LAKE_1";
        c.Filter();
        ASSERT_EQ(c.filtered.size(), 1u);
        EXPECT_EQ(c.shots[c.filtered.front()].name, "lake_1.BMP");
        EXPECT_TRUE(c.Back());
        c.preview = 0;
        c.Step(-1);
        EXPECT_EQ(c.preview, 1);
        EXPECT_TRUE(c.Back());
        EXPECT_FALSE(c.Back());
    }
}
