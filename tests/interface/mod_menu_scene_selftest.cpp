#include "client/ui/ModScreen.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/SceneView.hpp"
#include "client/systems/text/McFont.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;
using namespace perlin::ui::draw;
// Only the input caret adapter is stubbed; BuildModScreen and SceneView are production code.
namespace perlin::ui {
    std::vector<SceneRun> TextFieldRuns(const std::string& v, bool caret) {
        return kit::Plain(v + (caret ? "_" : ""));
    }
}
namespace {
    struct TestTextures : TextureSource {
        int scale = 1;
        TexInfo Get(const std::string& k) override {
            return {k.starts_with("mcfont:") ? 2u : 1u, 256, 256};
        }
        int Device() const override {
            return scale;
        }
    };
}

TEST(ModMenuScene, TextStaysInsideTheViewport) {
    McFont::Instance().UseBuiltin();
    TestTextures tex;
    std::vector<ModEntry> rows(20);
    for (auto& r : rows) {
        r.name = std::string(300, 'W') + " super long mod name";
        r.desc = std::string(200, 'M') + "\nSecond line\nThird line\nFourth line";
        r.badge = "Needs extraordinary approval";
        r.icon = "mchead:mod:default";
        r.badgeColor = 2;
    }
    ModDetail d;
    d.valid = true;
    d.name = rows[0].name;
    d.badge = rows[0].badge;
    d.badgeColor = 2;
    d.version = std::string(120, '9');
    d.author = std::string(120, 'a');
    d.icon = rows[0].icon;
    d.body = rows[0].desc;
    d.hasSettings = true;
    d.toggleLabel = "Allow and enable an extraordinarily long label";
    d.reloadLabel = "Reload";
    d.settingsLabel = "Settings";
    int count = 0;
    for (int w : {320, 400, 640, 960})
        for (int h : {240, 360, 540})
            for (int scale = 1; scale <= 4; scale++) {
                tex.scale = scale;
                auto l = ComputeModScreenLayout(int(rows.size()), d, w, h);
                auto doc = BuildModScreen(rows, 0, d, "Mods", std::string(80, 'Q'), true, "Showing 20 mods",
                                          "Search...", "Open Mods Folder", "Done", l.maxScroll * .5f,
                                          l.maxDetailScroll * .5f, w, h);
                Rendered out;
                RenderScene(doc.scene, {}, tex, w, h, out);
                int fontBatches = 0;
                for (const auto& b : out.batches)
                    if (b.texture == 2) {
                        ++fontBatches;
                        EXPECT_TRUE(b.scissor) << "unclipped font batch in mod menu";
                        EXPECT_GE(b.rect[0], 0) << "text scissor outside viewport";
                        EXPECT_GE(b.rect[1], 0);
                        EXPECT_LE(b.rect[0] + b.rect[2], w * scale);
                        EXPECT_LE(b.rect[1] + b.rect[3], h * scale);
                    }
                EXPECT_GT(fontBatches, 5) << "missing rendered labels";
                for (const auto& hit : out.hits)
                    if (hit.node && hit.node->id.starts_with("md") && hit.node->id.size() > 2 &&
                        std::isdigit(static_cast<unsigned char>(hit.node->id[2]))) {
                        EXPECT_GE(hit.x0, l.leftX) << "mod card hit escaped list";
                        EXPECT_LE(hit.x1, l.leftX + l.leftW);
                        EXPECT_GE(hit.cy0, l.listTop);
                        EXPECT_LE(hit.cy1, l.listBottom);
                    }
                ++count;
            }
}
