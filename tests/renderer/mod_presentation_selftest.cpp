#include "client/systems/gfx/Tessellator.hpp"
#include "client/ui/WidgetOverrides.hpp"
#include "world/movement/VerticalMotion.hpp"

#include <gtest/gtest.h>

TEST(ModPresentation, WidgetOverrides) {
    using namespace perlin;
    auto& overrides = mods::PresentationOverrides::Get();
    ui::Scene source;
    source.theme = ui::Theme::Inventory;
    ui::SceneNode panel;
    panel.id = "panel";
    ui::SceneNode child;
    child.id = "title";
    child.kind = ui::SceneNode::Label;
    panel.children.push_back(child);
    source.nodes.push_back(panel);
    overrides.SetWidgets("first", {{"inventory", "title", false, 8, 3, "Tools"}});
    auto generation = overrides.Revision();
    overrides.SetWidgets("first", {{"inventory", "title", false, 8, 3, "Tools"}});
    EXPECT_EQ(generation, overrides.Revision());
    auto original = overrides.Widgets();
    auto scene = source;
    ui::ApplyWidgetOverrides(scene, *original);
    auto& label = scene.nodes.front().children.front();
    EXPECT_EQ(label.x, 8);
    EXPECT_EQ(label.y, 3);
    EXPECT_EQ(label.runs.front().text, "Tools");
    overrides.SetWidgets("second", {{"*", "panel", true}});
    ui::ApplyWidgetOverrides(scene, *overrides.Widgets());
    EXPECT_TRUE(scene.nodes.empty());
    overrides.SetWidgets("first", {});
    overrides.SetWidgets("second", {});
    EXPECT_FALSE(overrides.Widgets());
    EXPECT_TRUE(source.nodes.front().children.front().runs.empty());
    ui::ApplyWidgetOverrides(source, *original);
    EXPECT_EQ(source.nodes.front().children.front().x, 8);
}

TEST(ModPresentation, MovementOverrides) {
    using namespace perlin;
    auto& overrides = mods::PresentationOverrides::Get();

    struct Input {
        float gravityScale = 1, jumpScale = 1;
        bool flying = true, noClip = false;
    } input;
    struct Attributes {
        float speed = 0.1f;
    } attributes;
    overrides.SetMovement("test", {0.5f, 2, 1.5f, true}, true);
    overrides.ApplyMovement(input, attributes);
    EXPECT_TRUE(input.noClip);
    EXPECT_EQ(input.jumpScale, 2);
    EXPECT_EQ(attributes.speed, 0.15f);
    float fall = 0;
    const auto drop = [&](float scale) {
        auto gravity = *physics::bds::GroundGravity(0, {}, false);
        gravity.acceleration *= scale;
        return physics::bds::GroundVerticalDrag(physics::bds::ApplyGravity(0, fall, gravity), true);
    };
    const auto normal = drop(1), tuned = drop(input.gravityScale);
    EXPECT_EQ(tuned, normal * 0.5f);
    overrides.SetMovement("test", {}, false);
    input = {};
    overrides.ApplyMovement(input, attributes);
    EXPECT_FALSE(input.noClip);
    EXPECT_EQ(input.gravityScale, 1);
}

TEST(Tessellator, DropsUncapturedQuads) {
    using namespace perlin;

    Tessellator t;
    t.Begin();
    t.EnterSection(0);
    t.SetLayer(RenderLayer::Solid);
    t.SetMaterial(0.25f, true);
    const float xyz[4][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    t.AddQuad(xyz, xyz, uv, false, 0.0f, 0.0f);
    t.End();
    EXPECT_TRUE(t.Indices(RenderLayer::Solid).empty());
    EXPECT_EQ(t.Indices(RenderLayer::TranslucentCull).size(), 6);
    EXPECT_EQ((t.Vertices()[0].rgba >> 24), 64);
    EXPECT_EQ((t.Vertices()[0].light & 65535), PackLight(15, 15));
    t.Begin();
    t.EnterSection(0);
    t.SetLayer(RenderLayer::Solid);
    t.AddQuad(xyz, xyz, uv, false, 0.0f, 0.0f);
    t.End();
    EXPECT_EQ(t.Indices(RenderLayer::Solid).size(), 6);
    EXPECT_EQ((t.Vertices()[0].rgba >> 24), 255);
}
