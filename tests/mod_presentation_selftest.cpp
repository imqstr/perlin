#include "client/systems/gfx/Tessellator.hpp"
#include "client/ui/WidgetOverrides.hpp"
#include "world/movement/VerticalMotion.hpp"
#include <cstdio>

#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr, "failed line %d: %s\n", __LINE__, #condition);                              \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (false)

int main() {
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
    CHECK(generation == overrides.Revision());
    auto original = overrides.Widgets();
    auto scene = source;
    ui::ApplyWidgetOverrides(scene, *original);
    auto& label = scene.nodes.front().children.front();
    CHECK(label.x == 8 && label.y == 3 && label.runs.front().text == "Tools");
    overrides.SetWidgets("second", {{"*", "panel", true}});
    ui::ApplyWidgetOverrides(scene, *overrides.Widgets());
    CHECK(scene.nodes.empty());
    overrides.SetWidgets("first", {});
    overrides.SetWidgets("second", {});
    CHECK(!overrides.Widgets());
    CHECK(source.nodes.front().children.front().runs.empty());
    ui::ApplyWidgetOverrides(source, *original);
    CHECK(source.nodes.front().children.front().x == 8);

    struct Input {
        float gravityScale = 1, jumpScale = 1;
        bool flying = true, noClip = false;
    } input;
    struct Attributes {
        float speed = 0.1f;
    } attributes;
    overrides.SetMovement("test", {0.5f, 2, 1.5f, true}, true);
    overrides.ApplyMovement(input, attributes);
    CHECK(input.noClip && input.jumpScale == 2 && attributes.speed == 0.15f);
    float fall = 0;
    const auto drop = [&](float scale) {
        auto gravity = *physics::bds::GroundGravity(0, {}, false);
        gravity.acceleration *= scale;
        return physics::bds::GroundVerticalDrag(physics::bds::ApplyGravity(0, fall, gravity), true);
    };
    const auto normal = drop(1), tuned = drop(input.gravityScale);
    CHECK(tuned == normal * 0.5f);
    overrides.SetMovement("test", {}, false);
    input = {};
    overrides.ApplyMovement(input, attributes);
    CHECK(!input.noClip && input.gravityScale == 1);

    Tessellator t;
    t.Begin();
    t.EnterSection(0);
    t.SetLayer(RenderLayer::Solid);
    t.SetMaterial(0.25f, true);
    const float xyz[4][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};
    const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    t.AddQuad(xyz, xyz, uv, false, 0.0f, 0.0f);
    t.End();
    CHECK(t.Indices(RenderLayer::Solid).empty());
    CHECK(t.Indices(RenderLayer::TranslucentCull).size() == 6);
    CHECK((t.Vertices()[0].rgba >> 24) == 64);
    CHECK((t.Vertices()[0].light & 65535) == PackLight(15, 15));
    t.Begin();
    t.EnterSection(0);
    t.SetLayer(RenderLayer::Solid);
    t.AddQuad(xyz, xyz, uv, false, 0.0f, 0.0f);
    t.End();
    CHECK(t.Indices(RenderLayer::Solid).size() == 6);
    CHECK((t.Vertices()[0].rgba >> 24) == 255);
    std::puts("mod widget, movement and terrain override checks passed");
}
