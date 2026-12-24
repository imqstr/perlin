#include "../support/TempDirectory.hpp"
#include "client/ui/Hud.hpp"
#include "util/ResourcePaths.hpp"
#include "util/Resources.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace perlin::ui;
namespace fs = std::filesystem;

namespace {
    class HudOverlaysTest : public testing::Test {
    protected:
        HudOverlaysTest() {
            write("defaults/_perlin_java.json",
                  perlin::resources::ReadRequiredText(perlin::resources::path::kJavaHudOverrides));
            write("base/hud_screen.json", R"({"namespace":"hud",
                "hud_screen":{"type":"screen","size":["100%","100%"],
                    "controls":[{"content@hud.hud_content":{"layer":2}}]},
                "hud_content":{"type":"panel","size":["100%","100%"],"controls":[]}})");
        }

        void write(const char* file, const std::string& text) const {
            fs::create_directories((sandbox.Path() / file).parent_path());
            std::ofstream(sandbox.Path() / file) << text;
        }

        // The renderers that a frame reaches, with their layers.
        std::vector<std::string> drawn() {
            UiLibrary library;
            library.SetRoots({(sandbox.Path() / "pack").string(), (sandbox.Path() / "defaults").string(),
                              (sandbox.Path() / "base").string()});
            EXPECT_TRUE(library.Scan());
            BuildReport report;
            auto tree = BuildTree(library, "hud.hud_screen", EngineRootVariables(), report, true);
            EXPECT_TRUE(tree);
            restored = RestoreOverlays(library, *tree);
            EXPECT_FALSE(RestoreOverlays(library, *tree)) << "the overlays are added once";
            HudState state;
            HudData data(state);
            const auto frame = EvaluateTree(*tree, data, UiServices{}, 320, 180);
            std::vector<std::string> found;
            const auto collect = [&](const auto& self, const LNode& node) -> void {
                if (const auto renderer = node.Str("renderer"); !renderer.empty())
                    found.push_back(renderer + " " + std::to_string(node.layer));
                for (const auto& kid : node.kids)
                    self(self, *kid);
            };
            collect(collect, *frame);
            std::ranges::sort(found);
            return found;
        }

        const perlin::test::TempDirectory sandbox;
        bool restored = false;
    };

    const std::vector<std::string> kOverlays{"debug_renderer 42", "fire_renderer 2",
                                             "java_sidebar_renderer 32", "subtitle_renderer 32"};
}

TEST_F(HudOverlaysTest, StayInTheContentOfTheHud) {
    EXPECT_EQ(drawn(), kOverlays);
    EXPECT_FALSE(restored);
}

TEST_F(HudOverlaysTest, SurviveAPackThatReplacesTheContent) {
    write("pack/hud_screen.json", R"({"namespace":"hud","hud_content":{"type":"panel","controls":[]}})");
    EXPECT_EQ(drawn(), kOverlays);
    EXPECT_TRUE(restored);
}

TEST_F(HudOverlaysTest, SurviveAnOrderOfTheRoot) {
    // The first control reads the second one, so the root builds its children in another order.
    write("pack/hud_screen.json", R"({"namespace":"hud","hud_screen":{"type":"screen","controls":[
        {"reader":{"type":"label","text":"#text","bindings":[{"binding_type":"view",
            "source_control_name":"source","source_property_name":"#text","target_property_name":"#text"}]}},
        {"source":{"type":"label","text":"source"}}]}})");
    EXPECT_EQ(drawn(), kOverlays);
    EXPECT_TRUE(restored);
}

TEST(HudElementRects, CoverWhatAnElementDraws) {
    HudState state;
    state.guiW = 427;
    state.guiH = 240;
    state.health = state.displayHealth = state.maxHealth = 20;
    UiServices services;
    SceneEmitter emitter;
    RegisterHudRenderers(emitter, state, services);
    // The game gives this control a size of one pixel.
    LNode hearts;
    hearts.type = "custom";
    hearts.ax = hearts.x = 122;
    hearts.ay = hearts.y = 200;
    hearts.w = hearts.h = 1;
    hearts.p.Set("renderer", perlin::json::Value(std::string("heart_renderer")));

    ClearHudElementRects();
    EXPECT_FALSE(HudElementRect("heart_renderer").valid) << "nothing is drawn yet";
    emitter.Emit(hearts, state.guiW, state.guiH);
    const auto rect = HudElementRect("heart_renderer");
    EXPECT_TRUE(rect.valid);
    EXPECT_EQ(rect.x, 122);
    EXPECT_EQ(rect.w, 81) << "ten hearts of nine pixels, eight pixels apart";
    EXPECT_GE(rect.h, 9);
    ClearHudElementRects();
    EXPECT_FALSE(HudElementRect("heart_renderer").valid) << "a hidden element does not keep its place";
}
