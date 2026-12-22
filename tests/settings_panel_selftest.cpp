#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/screen/screens/pause/options/SettingsPanel.hpp"
#include "client/ui/Scrollbar.hpp"
#include <cassert>

int main() {
    using namespace perlin::screen::settings;
    assert(Matches(Fold("  FPS max"), "Video Settings Max Framerate fps"));
    assert(Matches(Fold("anti alias"), "Quality Anti-aliasing"));
    assert(Matches(Fold("chat   size"), "Chat Text Size"));
    assert(!Matches(Fold("audio size"), "Chat Text Size"));
    assert(Matches(Fold(""), "Anything"));
    assert(Matches(Fold("日本語"), "Language 日本語"));
    for (const int w : {320, 426, 640, 960, 1920}) {
        Layout l(w, w * 9 / 16);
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
