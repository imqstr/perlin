#include "client/systems/config/UiExperiments.hpp"
#include "client/systems/model/ButtonPalette.hpp"
#include "client/ui/draw/SceneView.hpp"
#include "client/ui/Scrollbar.hpp"
#include "client/ui/GuiScale.hpp"

#include <cstdio>
#include <cstdlib>

using namespace perlin;
using namespace perlin::ui;
using namespace perlin::ui::draw;

namespace {
    struct Source final : TextureSource {
        int reads = 0;
        TexInfo Get(const std::string&) override {
            ++reads;
            return {1, 16, 16};
        }
        int Device() const override {
            return 2;
        }
    };
    int measurements = 0;
    void Check(bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            std::abort();
        }
    }
}

// Deterministic text metrics keep the scene test independent of installed resource packs.
namespace perlin::ui::draw {
    Face FaceFromFamily(std::string_view, float, bool, bool) {
        return {};
    }
    FontMetrics MetricsFor(const Face&) {
        return {};
    }
    float ExactStringWidth(const Face&, std::string_view text) {
        ++measurements;
        return 6.f * static_cast<float>(text.size());
    }
    float EmitText(const Face&, std::string_view, float, float, Color, TextSink&) {
        return 0;
    }
    uint32_t FontStamp() {
        return 1;
    }
}

int main() {
    for (int scale : {1, 2, 3, 4, 6}) {
        const auto doll = PlacePaperDoll(320, 180, scale, 1.f);
        const float baseline = 16.5f * .9f * scale;
        Check(std::abs(doll.pixelsPerBlock - baseline) < .0001f, "100% equals previous 90%");
        Check(std::abs(doll.centerX - .55f * baseline - 3.f * scale - 22.5f) < .0001f,
              "pose independent horizontal anchor");
        Check(std::abs(doll.feetY - 2.05f * baseline - 3.f * scale - 22.5f) < .0001f,
              "constant vertical inset");
    }
    for (bool horizontal : {false, true}) {
        JsonScrollDrag drag;
        float offset = 40;
        const auto update = [&](float pos, bool press, bool down) {
            const Scrollbar bar{90, 0, 10, 100, offset * .4f, 20, 200};
            return drag.Update(bar, horizontal, 100, horizontal ? pos : 95, horizontal ? 95 : pos, press,
                               down, offset);
        };
        Check(update(80, true, true) && offset == 140, "rail pages one viewport");
        Check(update(88, false, false) && offset == 140, "rail release consumed");
        Check(update(60, true, true) && offset == 140, "preserve grab");
        Check(update(44, false, true) && offset == 100, "drag uses thumb travel");
        Check(update(-100, false, true) && offset == 0, "start clamp");
        Check(update(60, false, true) && offset == 140, "return after overshoot");
        Check(update(145, false, false) && offset == 200, "release outside");
        Check(!update(90, false, false), "no second release");
    }
    Source source;
    std::vector<Batch> batches;
    {
        std::vector<Batch> pool(1);
        pool.front().vertices.resize(40);
        pool.front().indices.resize(60);
        pool.front().texture = 91;
        pool.front().glint = true;
        const auto* v = pool.front().vertices.data();
        const auto* i = pool.front().indices.data();
        Canvas reused(source, batches, &pool);
        reused.Quad(2, 0, 0, 10, 10, 0, 0, 1, 1, 0xffffffff);
        const auto& batch = batches.at(0);
        Check(batch.vertices.data() == v && batch.indices.data() == i && batch.vertices.size() == 4 &&
                  batch.indices.size() == 6 && !batch.glint && batch.texture == 2,
              "Recycled CPU storage without stale geometry or draw state");
        batches.clear();
    }
    Canvas c(source, batches);
    c.PushClip(0, 0, 220, 240);
    c.Item("hidden", 5, -100, 16, 16, 1, false);
    Check(source.reads == 0 && batches.empty(), "Clipped icon fetched a texture");
    c.Item("overlap", 5, -18, 16, 16, 1, false);
    Check(source.reads == 1 && batches.empty(), "Potentially visible oversized icon was skipped");
    source.reads = 0;
    for (int i = 0; i < 150; ++i) {
        const float y = static_cast<float>(i * 20 - 600);
        c.Solid(0, y, 200, 18, {30, 60, 50, 230});
        for (int k = 0; k < 16; ++k)
            c.Quad(2, static_cast<float>(k * 7 + 8), y + 4, 6, 8, 0, 0, 1, 1, 0xffffffff);
    }
    Check(batches.size() == 2 && batches[0].vertices.size() == 48 && batches[1].vertices.size() == 768 &&
              source.reads == 1,
          "Clipped list emitted hidden rows");
    c.PushClip(400, 400, 420, 420);
    c.Quad(1, 0, 0, 500, 500, 0, 0, 1, 1, 0xffffffff);
    Check(c.ClipEmpty() && batches.size() == 2, "Empty nested clip");
    c.PopClip();
    batches.clear();
    auto quad = [&](uint32_t texture, float x) {
        c.Quad(texture, x, 12, 10, 12, 0, 0, 1, 1, 0x80808080);
    };
    quad(1, 0);
    quad(2, 9);
    quad(1, 18);
    Check(batches.size() == 3 && batches[1].texture == 2, "Overlapping alpha layers reordered");
    quad(1, 220);
    quad(1, -10);
    c.Quad(2, 1, 1, 2, 2, 0, 0, 1, 1, 0);
    Check(batches.back().vertices.size() == 4 && batches.size() == 3, "Invisible quad");
    quad(1, 219.75f);
    Check(batches.back().vertices.size() == 8, "Partially visible geometry culled");
    c.SetShift(0);
    quad(1, 500);
    Check(batches.size() == 4 && batches.back().shift == 0, "Movable geometry culled");
    c.SetShift(-1);
    c.SetLayer(UiLayer::Top);
    quad(1, 25);
    c.PopClip();
    quad(1, 50);
    Check(batches.size() == 6 && !batches.back().scissor, "Layer or clip barrier lost");
    c.SetLayer(UiLayer::Gui);
    quad(1, 70);
    Check(batches.size() == 7, "Layer boundary lost");

    Scene scene;
    auto& label = scene.nodes.emplace_back();
    label.kind = SceneNode::Label;
    label.w = 120;
    label.runs.emplace_back().text = "Sample";
    Rendered out;
    RenderScene(scene, {}, source, 320, 240, out);
    Check(measurements == 1 && HitTest(out, 1, 1) == 0, "Label measured twice or lost its hit box");
    label.x = 50;
    RenderScene(scene, {}, source, 320, 240, out);
    Check(measurements == 2 && HitTest(out, 1, 1) < 0 && HitTest(out, 51, 1) == 0,
          "Stale label geometry after a scene change");

    scene.theme = Theme::Title;
    label.cls = "txt footer";
    RenderScene(scene, {}, source, 320, 240, out);
    Check(out.batches.empty(), "Footer should draw only text");
    {
        // Hover artwork drawn beyond a JSON UI button must not extend the area that reacts.
        Scene form;
        form.theme = Theme::Hud;
        const auto add = [&](const char* id, float x) {
            auto& button = form.nodes.emplace_back();
            button.cls = "bt";
            button.id = id;
            button.x = x;
            button.w = button.h = 20;
            auto& art = button.children.emplace_back();
            art.kind = SceneNode::Image;
            art.src = "textures/frame";
            art.z = "5";
            art.x = art.y = -3;
            art.w = art.h = 80;
        };
        form.nodes.reserve(2);
        add("left", 10);
        add("right", 40);
        RenderScene(form, {}, source, 320, 240, out);
        const auto hit = [&](float x, float y, int below = INT_MAX) {
            for (int i = HitTest(out, x, y, below); i >= 0; i = out.hits[static_cast<size_t>(i)].parent)
                if (!out.hits[static_cast<size_t>(i)].node->id.empty())
                    return out.hits[static_cast<size_t>(i)].node->id;
            return std::string();
        };
        Check(hit(15, 5) == "left" && hit(45, 5) == "right", "Buttons react inside their rectangle");
        Check(hit(8, 5).empty() && hit(35, 5).empty() && hit(45, 30).empty(),
              "Overflowing hover artwork must not hold the pointer");
        Check(HitTest(out, 15, 5, 0) == -1, "Nothing is painted below the first hit");
    }
    if (UiExperiments()) {
        for (auto theme : {Theme::Title, Theme::Options, Theme::Form, Theme::Inventory, Theme::Hud}) {
            Scene buttons;
            buttons.theme = theme;
            auto& button = buttons.nodes.emplace_back();
            button.cls = "btn";
            button.w = 200;
            button.h = 20;
            if (theme == Theme::Options)
                button.kind = SceneNode::Button;
            else {
                auto& art = button.children.emplace_back();
                if (theme == Theme::Title) {
                    art.kind = SceneNode::Image;
                    art.src = "mcres:ui_menu_btn.png";
                } else if (theme == Theme::Inventory) {
                    button.cls = "rbtn bevel";
                    button.h = 18;
                } else if (theme == Theme::Hud) {
                    button.cls = "bt";
                    art.kind = SceneNode::Image;
                    art.src = "textures/ui/button_default";
                    art.w = 200;
                    art.h = 20;
                } else
                    art.cls = "rim";
            }
            for (int state = 0; state < 3; ++state) {
                HoverSet hover;
                if (state)
                    hover.insert(&button);
                out.primaryDown = state == 2;
                RenderScene(buttons, hover, source, 320, 240, out);
                Check(out.batches.size() == 1 && out.usesHover, "Button must batch and respond to hover");
                const auto& v = out.batches.front().vertices;
                Check(v.size() == (state == 2 ? 12 : 16), "Incorrect bevel layer count");
                Check(v.front().y == (state == 2 ? 2 : 0), "Pressed edge offset");
                Check(v.front().abgr == PackPremultiplied(Rgb(0x08090b)), "Button outline");
                if (state != 2)
                    Check(v[4].abgr == PackPremultiplied(Rgb(state == 1 ? 0x202226 : 0x121316)),
                          "Button bottom shadow");
                Check(v[v.size() - 8].abgr == PackPremultiplied(Rgb(state == 0   ? button::rim
                                                                    : state == 1 ? button::hoverRim
                                                                                 : button::pressedRim)),
                      "Button rim");
                Check(v.back().abgr == PackPremultiplied(Rgb(state == 0   ? button::face
                                                             : state == 1 ? button::hoverFace
                                                                          : button::pressedFace)),
                      "Button face colour");
            }
        }
    }
}
