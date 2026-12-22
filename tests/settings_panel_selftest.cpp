#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/screen/screens/pause/options/SettingsIcons.hpp"
#include "client/ui/Scrollbar.hpp"
#include <cassert>
#include "client/systems/config/ParticleDensity.hpp"

int main() {
    using namespace perlin::screen::settings;
    assert(Matches(Fold("  FPS max"), "Video Settings Max Framerate fps"));
    assert(Matches(Fold("anti alias"), "Quality Anti-aliasing"));
    assert(Matches(Fold("chat   size"), "Chat Text Size"));
    assert(!Matches(Fold("audio size"), "Chat Text Size"));
    assert(Matches(Fold(""), "Anything"));
    assert(Matches(Fold("日本語"), "Language 日本語"));
    static_assert(int(Page::Resources) + 2 == int(Page::Storage));
    assert(tiles[int(Page::Mouse)] == "ui/settings/keyboard_mouse.png");
    assert(std::string_view(categories[int(Page::Resources)].group) == "Content");
    assert(std::string_view(categories[int(Page::Storage)].group) == "System");
    for (int rate : {0, 5, 25, 50, 100, 125, 200}) {
        perlin::particle::Density density{rate};
        int emitted = 0;
        for (int i = 0; i < 100; ++i)
            emitted += density.Emit();
        assert(emitted == rate);
        assert(density.Emit(100) == rate);
    }
    State state;
    state.pendingResources = {"a", "b", "c"};
    state.MovePack(2, 0);
    assert((state.pendingResources == std::vector<std::string>{"c", "a", "b"}));
    state.MovePack(0, 3);
    state.MovePack(0, -1);
    assert(state.pendingResources.front() == "c");
    state.MovePack(0, 2);
    assert(state.pendingResources.back() == "c");
    const std::string art(perlin::programmerart::kFileName);
    state.pendingResources = {"a", art, "b"};
    perlin::programmerart::PinLast(state.pendingResources);
    assert(state.MovableCount() == 2);
    state.MovePack(2, 0);
    state.MovePack(1, 2);
    assert((state.pendingResources == std::vector<std::string>{"a", "b", art}));
    state.MovePack(0, 1);
    assert((state.pendingResources == std::vector<std::string>{"b", "a", art}));
    float depth = 0;
    state.shaderEditor = true;
    state.libraryScroll = 91;
    state.shaderPath = {{"Lighting", 23}, {"Shadows", 41}};
    state.Back(depth);
    assert(depth == 41 && state.shaderEditor && state.shaderPath.size() == 1);
    state.Back(depth);
    assert(depth == 23 && state.shaderEditor && state.shaderPath.empty());
    state.Back(depth);
    assert(depth == 91 && !state.shaderEditor);
    float scroll = 54;
    state.search = "pack";
    state.Open(Page::Resources, scroll);
    assert(scroll == 0 && state.back);
    state.Back(scroll);
    assert(state.search == "pack");
    assert(Popup::Place(0, 100, 20, 26, 0, 0).visible == 0);
    assert(state.page == Page::Video && scroll == 54 && !state.back);
    for (int i = 0; i < count; ++i) {
        auto icon = Icon(i);
        assert(icon.width == 12 && icon.height == 12 && icon.pixels.size() == 576);
        for (int j = 0; j < i; ++j)
            assert(Icon(j).pixels != icon.pixels);
    }
    for (const int w : {320, 426, 640, 960, 1920}) {
        Layout l(w, w * 9 / 16);
        for (int row : {l.top + 2, l.top + l.viewport() / 2, l.bottom - 26})
            for (int total : {1, 3, 8, 100}) {
                auto popup = Popup::Place(l.top + 2, l.bottom - 2, row, 26, total, 200);
                assert(popup.y >= l.top + 2 && popup.y + 18 * popup.visible <= l.bottom - 2);
                assert(popup.first + popup.visible == total && popup.first >= 0);
            }
        assert(l.slider < l.control && l.slider > 12);
        auto below = Popup::Place(0, 200, 10, 20, 3, 0);
        auto above = Popup::Place(0, 200, 170, 20, 3, 0);
        assert(below.y == 30 && above.y + above.visible * 18 == 170);
        assert(l.viewport() > 0 && l.slider > 8);
        assert(l.left + std::max(l.button, 62) <= l.right - 3 * l.button - 8);
        for (int i = 0; i < count; ++i) {
            assert(*categories[i].name);
            if (i)
                assert(l.nav[i] >= l.nav[i - 1] + 19);
            l.Add(true, false);
            l.Add(false, true);
            l.Add(false, false);
        }
        assert(l.height == count * 80);
        assert(l.nav.back() + 19 == l.sideHeight);
        const float max = l.height - l.viewport();
        auto bar = perlin::ui::MakeScrollbar(l.right - 6, l.top + 2, l.viewport(), l.height, 0, max, 12, 5);
        assert(bar.Contains(bar.x + 1, bar.thumbY + 1));
        assert(bar.ScrollFor(l.bottom, bar.Grab(bar.top)) == max);
        assert(bar.ScrollFor(l.top, 1) == 0);
    }
}
