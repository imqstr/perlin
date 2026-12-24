#include "client/ui/draw/SceneView.hpp"
#include "client/systems/text/McFont.hpp"
#include <gtest/gtest.h>
#include <cmath>
#include <vector>
using namespace perlin::ui;
using namespace perlin::ui::draw;
namespace {
    struct Textures : TextureSource {
        int scale = 1;
        TexInfo Get(const std::string&) override {
            return {1, 256, 256};
        }
        int Device() const override {
            return scale;
        }
    };
    std::vector<perlin::UiVertex> geometry(SceneNode label, Textures& tex) {
        Scene scene;
        scene.theme = Theme::Hud;
        scene.nodes.push_back(std::move(label));
        Rendered render;
        RenderScene(scene, {}, tex, 400, 200, render);
        std::vector<perlin::UiVertex> out;
        for (const auto& batch : render.batches)
            out.insert(out.end(), batch.vertices.begin(), batch.vertices.end());
        return out;
    }
}
TEST(UiFractionalText, GlyphsDoNotDependOnColorCodes) {
    McFont::Instance().UseBuiltin();
    Textures tex;
    for (int device = 1; device <= 4; ++device)
        for (float size : {4.0f, 6.4f, 8.0f, 10.0f})
            for (const char* alignment : {"left", "center", "right"}) {
                tex.scale = device;
                SceneNode n;
                n.kind = SceneNode::Text;
                n.x = 10.13f;
                n.y = 10.17f;
                n.w = 340.1f;
                n.h = 20.0f;
                n.size = size;
                n.lineHeight = 9 * size / 8;
                n.align = alignment;
                // Split inside words as well as between them, like Bedrock formatting runs.
                SceneRun r;
                r.text = "Alpha beat Beta - Midfight";
                n.runs = {r};
                auto joined = geometry(n, tex);
                n.runs.clear();
                for (char c : r.text) {
                    SceneRun part;
                    part.text = std::string(1, c);
                    part.colored = "1";
                    part.color = "#ff5555";
                    n.runs.push_back(part);
                }
                auto split = geometry(n, tex);
                ASSERT_FALSE(joined.empty()) << "glyph count mismatch";
                ASSERT_EQ(joined.size(), split.size());
                for (size_t i = 0; i < joined.size(); ++i) {
                    ASSERT_NEAR(joined[i].x, split[i].x, .0002f)
                        << "geometry depends on color segmentation: " << device << " " << size << " "
                        << alignment << " vertex " << i;
                    ASSERT_NEAR(joined[i].y, split[i].y, .0002f);
                    ASSERT_NEAR(joined[i].u, split[i].u, .0002f);
                    ASSERT_NEAR(joined[i].v, split[i].v, .0002f);
                }
            }
}
