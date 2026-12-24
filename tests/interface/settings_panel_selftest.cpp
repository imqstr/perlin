#include "client/screen/screens/pause/options/SettingsIcons.hpp"
#include "client/ui/Scrollbar.hpp"
#include "client/systems/config/ParticleDensity.hpp"

#include <gtest/gtest.h>

TEST(SettingsPanel, SearchMatchesFoldedText) {
    using namespace perlin::screen::settings;
    EXPECT_TRUE(Matches(Fold("  FPS max"), "Video Settings Max Framerate fps"));
    EXPECT_TRUE(Matches(Fold("anti alias"), "Quality Anti-aliasing"));
    EXPECT_TRUE(Matches(Fold("chat   size"), "Chat Text Size"));
    EXPECT_FALSE(Matches(Fold("audio size"), "Chat Text Size"));
    EXPECT_TRUE(Matches(Fold(""), "Anything"));
    EXPECT_TRUE(Matches(Fold("日本語"), "Language 日本語"));
    static_assert(int(Page::Resources) + 2 == int(Page::Storage));
    EXPECT_EQ(tiles[int(Page::Mouse)], "ui/settings/keyboard_mouse.png");
    EXPECT_EQ(std::string_view(categories[int(Page::Resources)].group), "Content");
    EXPECT_EQ(std::string_view(categories[int(Page::Storage)].group), "System");
}

TEST(SettingsPanel, FrameRateSlider) {
    using namespace perlin::screen::settings;
    for (int rate : {0, 5, 25, 50, 100, 125, 200}) {
        perlin::particle::Density density{rate};
        int emitted = 0;
        for (int i = 0; i < 100; ++i)
            emitted += density.Emit();
        EXPECT_EQ(emitted, rate);
        EXPECT_EQ(density.Emit(100), rate);
    }
}

TEST(SettingsPanel, PacksMoveAroundThePinnedPack) {
    using namespace perlin::screen::settings;
    State state;
    state.pendingResources = {"a", "b", "c"};
    state.MovePack(2, 0);
    EXPECT_EQ(state.pendingResources, (std::vector<std::string>{"c", "a", "b"}));
    state.MovePack(0, 3);
    state.MovePack(0, -1);
    EXPECT_EQ(state.pendingResources.front(), "c");
    state.MovePack(0, 2);
    EXPECT_EQ(state.pendingResources.back(), "c");
    const std::string art(perlin::programmerart::kFileName);
    state.pendingResources = {"a", art, "b"};
    perlin::programmerart::PinLast(state.pendingResources);
    EXPECT_EQ(state.MovableCount(), 2);
    state.MovePack(2, 0);
    state.MovePack(1, 2);
    EXPECT_EQ(state.pendingResources, (std::vector<std::string>{"a", "b", art}));
    state.MovePack(0, 1);
    EXPECT_EQ(state.pendingResources, (std::vector<std::string>{"b", "a", art}));
}

TEST(SettingsPanel, BackReturnsThroughTheShaderEditor) {
    using namespace perlin::screen::settings;
    State state;
    float depth = 0;
    state.shaderEditor = true;
    state.libraryScroll = 91;
    state.shaderPath = {{"Lighting", 23}, {"Shadows", 41}};
    state.Back(depth);
    EXPECT_EQ(depth, 41);
    EXPECT_TRUE(state.shaderEditor);
    EXPECT_EQ(state.shaderPath.size(), 1);
    state.Back(depth);
    EXPECT_EQ(depth, 23);
    EXPECT_TRUE(state.shaderEditor);
    EXPECT_TRUE(state.shaderPath.empty());
    state.Back(depth);
    EXPECT_EQ(depth, 91);
    EXPECT_FALSE(state.shaderEditor);
}

TEST(SettingsPanel, BackRestoresTheSearch) {
    using namespace perlin::screen::settings;
    State state;
    float scroll = 54;
    state.search = "pack";
    state.Open(Page::Resources, scroll);
    EXPECT_EQ(scroll, 0);
    EXPECT_TRUE(state.back);
    state.Back(scroll);
    EXPECT_EQ(state.search, "pack");
    EXPECT_EQ(Popup::Place(0, 100, 20, 26, 0, 0).visible, 0);
    EXPECT_EQ(state.page, Page::Video);
    EXPECT_EQ(scroll, 54);
    EXPECT_FALSE(state.back);
}

TEST(SettingsPanel, LayoutFitsEveryScreen) {
    using namespace perlin::screen::settings;
    for (int i = 0; i < count; ++i) {
        auto icon = Icon(i);
        EXPECT_EQ(icon.width, 12);
        EXPECT_EQ(icon.height, 12);
        EXPECT_EQ(icon.pixels.size(), 576);
        for (int j = 0; j < i; ++j)
            EXPECT_NE(Icon(j).pixels, icon.pixels);
    }
    for (const int w : {320, 426, 640, 960, 1920}) {
        Layout l(w, w * 9 / 16);
        for (int row : {l.top + 2, l.top + l.viewport() / 2, l.bottom - 26})
            for (int total : {1, 3, 8, 100}) {
                auto popup = Popup::Place(l.top + 2, l.bottom - 2, row, 26, total, 200);
                EXPECT_GE(popup.y, l.top + 2);
                EXPECT_LE(popup.y + 18 * popup.visible, l.bottom - 2);
                EXPECT_EQ(popup.first + popup.visible, total);
                EXPECT_GE(popup.first, 0);
            }
        EXPECT_LT(l.slider, l.control);
        EXPECT_GT(l.slider, 12);
        auto below = Popup::Place(0, 200, 10, 20, 3, 0);
        auto above = Popup::Place(0, 200, 170, 20, 3, 0);
        EXPECT_EQ(below.y, 30);
        EXPECT_EQ(above.y + above.visible * 18, 170);
        EXPECT_GT(l.viewport(), 0);
        EXPECT_GT(l.slider, 8);
        EXPECT_LE(l.left + std::max(l.button, 62), l.right - 3 * l.button - 8);
        for (int i = 0; i < count; ++i) {
            EXPECT_TRUE(*categories[i].name);
            if (i)
                EXPECT_GE(l.nav[i], l.nav[i - 1] + 19);
            l.Add(true, false);
            l.Add(false, true);
            l.Add(false, false);
        }
        EXPECT_EQ(l.height, count * 80);
        EXPECT_EQ(l.nav.back() + 19, l.sideHeight);
        const float max = l.height - l.viewport();
        auto bar = perlin::ui::MakeScrollbar(l.right - 6, l.top + 2, l.viewport(), l.height, 0, max, 12, 5);
        EXPECT_TRUE(bar.Contains(bar.x + 1, bar.thumbY + 1));
        EXPECT_EQ(bar.ScrollFor(l.bottom, bar.Grab(bar.top)), max);
        EXPECT_EQ(bar.ScrollFor(l.top, 1), 0);
    }
}
