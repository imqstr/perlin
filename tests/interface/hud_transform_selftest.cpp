#include "client/systems/hud/HudState.hpp"
#include "client/ui/HudRenderers.hpp"
#include "client/ui/SceneEmit.hpp"

#include <gtest/gtest.h>

using namespace perlin::ui;

namespace {
    class HudTransformTest : public testing::Test {
    protected:
        ~HudTransformTest() override {
            SetHudElementFilter({});
        }

        HudControlRect drawn(float scale, float alpha) {
            SetHudElementFilter([=](std::string_view, float&, float&, float& s, float& a) {
                s = scale;
                a = alpha;
                return true;
            });
            HudState state;
            state.armor = 20;
            SceneEmitter emitter;
            RegisterHudRenderers(emitter, state, {});
            LNode node;
            node.type = "custom";
            node.p.Set("renderer", perlin::json::Value("armor_renderer"));
            node.ax = node.x = 40;
            node.ay = node.y = 30;
            node.w = 81;
            node.h = 9;
            ClearHudElementRects();
            (void)emitter.Emit(node, 320, 180);
            return HudElementRect("armor_renderer");
        }
    };
}

TEST_F(HudTransformTest, ScalesAnElementAroundItsCentre) {
    const HudControlRect plain = drawn(1, 1), large = drawn(2, 1);
    ASSERT_TRUE(plain.valid);
    ASSERT_TRUE(large.valid);
    EXPECT_NEAR(large.w, plain.w * 2, 1e-3f);
    EXPECT_NEAR(large.h, plain.h * 2, 1e-3f);
    EXPECT_NEAR(large.x + large.w / 2, plain.x + plain.w / 2, 1e-3f);
    EXPECT_NEAR(large.y + large.h / 2, plain.y + plain.h / 2, 1e-3f);
    EXPECT_FALSE(drawn(1, 0).valid) << "an invisible element is not drawn";
}

TEST(SceneTransform, ReachesTextAndWhatIsInsideABox) {
    SceneWriter writer;
    writer.SetTransform({.x = 100, .y = 100, .scale = 2, .alpha = 0.5f});
    writer.BeginBox(90, 90, 20, 20, 1, "", "", false);
    writer.Text(100, 95, 10, 10, 1, {"64"}, {});
    writer.EndBox();
    writer.SetTransform({});
    writer.Rect(5, 6, 7, 8, 1, 1, 1, 1, 1);

    ASSERT_EQ(writer.Nodes().size(), 2u);
    const SceneNode& box = writer.Nodes()[0];
    EXPECT_EQ(box.x, 80);
    EXPECT_EQ(box.w, 40);
    ASSERT_EQ(box.children.size(), 1u);
    const SceneNode& text = box.children[0];
    EXPECT_EQ(text.x, 20) << "a child is placed in its box";
    EXPECT_EQ(text.y, 10);

    SceneWriter plain;
    plain.Text(0, 0, 10, 10, 1, {"64"}, {});
    EXPECT_EQ(text.size, plain.Nodes()[0].size * 2);
    EXPECT_NE(text.color, plain.Nodes()[0].color);

    const SceneNode& after = writer.Nodes()[1];
    EXPECT_EQ(after.x, 5);
    EXPECT_EQ(after.w, 7);
    EXPECT_TRUE(after.alpha.empty());
}
