#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/screen/screens/title/WardrobePanel.hpp"
#include <cassert>

int main() {
    using namespace perlin::screen::wardrobe_ui;
    assert(ValidName("jeb_") && ValidName("1234567890123456"));
    assert(!ValidName("") && !ValidName("abc/def") && !ValidName("12345678901234567"));
    for (int w : {320, 426, 640, 960}) {
        int h = w * 9 / 16;
        Layout l(w, h);
        assert(l.list.h > l.rowHeight && l.list.x + l.list.w < l.stage.x);
        assert(l.preview.w > 0 && l.preview.y + l.preview.h < l.arms.y);
        assert(l.tabs[2].w >= 58);
        for (auto menu : {Menu::SortBy, Menu::Arms}) {
            auto count = menu == Menu::SortBy ? 4 : 3;
            for (int i = 0; i < count; ++i) {
                Rect r = l.Choice(menu, i);
                assert(r.y >= 0 && r.y + r.h <= h && r.x >= 0 && r.x + r.w <= w);
                assert(r.Contains(r.x, r.y) && !r.Contains(r.x, r.y + r.h));
            }
        }
    }
    Row a, b;
    a.path = a.label = "a";
    b.path = b.label = "b";
    a.width = 128;
    b.width = 64;
    b.modified = 10;
    b.favorite = true;
    assert(Before(a, b, Sort::Name) && Before(a, b, Sort::Resolution));
    assert(Before(b, a, Sort::Recent) && Before(b, a, Sort::Favorites));
    a.path.clear();
    assert(Before(a, b, Sort::Recent));
    Panel p;
    p.search = "red";
    p.focused = true;
    p.menu = Menu::Player;
    p.scroll = 30;
    p.Open(Tab::Capes);
    assert(p.search.empty() && !p.focused && p.capeTarget && p.scroll == 0 && p.menu == Menu::Closed);
    p.lookup = std::make_shared<Lookup>();
    p.ready = true;
    p.ClearResult();
    assert(!p.lookup && !p.ready);
    std::vector<unsigned char> rgba(64 * 32 * 4);
    rgba[4 * 65] = 42;
    auto crop = CapeThumbnail(rgba, 64, 32);
    assert(crop.width == 10 && crop.height == 16 && crop.pixels[0] == 42);
    assert(CapeThumbnail({}, 64, 32).pixels.empty());
}
