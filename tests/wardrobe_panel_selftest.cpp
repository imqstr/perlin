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
        assert(l.tools[3].x + l.tools[3].w == l.list.x + l.list.w);
        assert(l.tools[2].x + l.tools[2].w < l.tools[3].x);
        assert(l.star.y + l.star.h < l.actions[2].y);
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
    a.width = 64;
    a.height = 64;
    b.height = 32;
    b.width = 64;
    b.modified = 10;
    b.favorite = true;
    assert(Before(a, b, Sort::Name) && Before(a, b, Sort::Resolution));
    assert(Before(b, a, Sort::Recent) && Before(b, a, Sort::Favorites));
    a.path.clear();
    assert(Before(a, b, Sort::Recent));
    assert(JavaSize(64, 32) && JavaSize(64, 64) && !JavaSize(128, 128));
    Row hd = b;
    hd.width = hd.height = 128;
    Row owned = b, custom = b, none;
    owned.cape = custom.cape = none.cape = true;
    custom.local = true;
    assert(!owned.BedrockOnly() && custom.BedrockOnly() && hd.BedrockOnly());
    for (auto sort : {Sort::Name, Sort::Resolution, Sort::Favorites, Sort::Recent}) {
        assert(Before(b, hd, sort) && Before(owned, custom, sort) && Before(none, owned, sort));
    }
    View view;
    view.rows = {none, owned, custom};
    view.Arrange(40, false);
    assert(view.total == 3 && view.rows[0].heading.empty());
    assert(view.rows[1].heading == "ALL" && view.rows[2].heading == "Bedrock Only");
    for (int i = 0; i < view.total; ++i) {
        const auto& r = view.rows[i];
        assert(view.HitRow(r.y) == i);
        assert(view.HitRow(r.y - 1) == -1);
        assert(view.HitRow(r.y + r.extent - 1) == -1);
    }
    view.rows = {b, hd, owned, custom};
    view.Arrange(44, true);
    assert(view.rows[0].heading == "Skins - ALL" && view.rows[3].heading == "Capes - Bedrock Only");
    Row steve, alex;
    steve.builtin = alex.builtin = true;
    alex.alex = true;
    for (auto order : {Sort::Recent, Sort::Name, Sort::Favorites, Sort::Resolution}) {
        std::vector<Row> skins = {alex, hd, steve, b};
        std::stable_sort(skins.begin(), skins.end(), [&](const Row& l, const Row& r) {
            return Before(l, r, order);
        });
        assert(!skins[0].builtin && skins[1].BedrockOnly() && skins[2].builtin && !skins[2].alex &&
               skins[3].alex);
    }
    assert(!steve.Editable() && !none.Editable() && owned.Editable() && hd.Editable());
    Panel p;
    p.editKey = "cape:java/id";
    p.editName = "  New Name  ";
    p.Rename("Migrator");
    assert(p.names.at(p.editKey) == "New Name");
    p.editName = "Migrator";
    p.Rename("Migrator");
    assert(p.names.empty());
    p.menu = Menu::Player;
    Layout compact(320, 180, &p);
    assert(compact.actions[0].y - compact.input.y == 26);
    p.lookupMessage = "Loading...";
    assert(Layout(320, 180, &p).dialog.h > compact.dialog.h);
    p.ready = true;
    assert(Layout(320, 180, &p).dialog.h == 143);
    p.ClearResult();
    p.search = "red";
    p.focused = true;
    p.menu = Menu::Player;
    p.scroll = 30;
    p.Open(Tab::Capes);
    assert(p.search.empty() && !p.focused && p.capeTarget && p.scroll == 0 && p.menu == Menu::Closed);
    p.lookup = std::make_shared<Lookup>();
    auto first = p.lookup;
    p.pin = true;
    p.ready = true;
    p.ClearResult();
    assert(!p.lookup && !p.ready && !p.pin);
    p.lookup = std::make_shared<Lookup>();
    first->finished.store(true);
    assert(!p.lookup->finished.load());
    std::vector<unsigned char> rgba(64 * 32 * 4);
    rgba[4 * 65] = 42;
    auto crop = CapeThumbnail(rgba, 64, 32);
    assert(crop.width == 10 && crop.height == 16 && crop.pixels[0] == 42);
    assert(CapeThumbnail({}, 64, 32).pixels.empty());
}
