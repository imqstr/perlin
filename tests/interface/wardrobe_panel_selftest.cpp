#include "client/screen/screens/title/WardrobePanel.hpp"
#include "client/systems/resources/SkinDownload.hpp"
#include "util/FileIo.hpp"

#include <gtest/gtest.h>

TEST(WardrobePanel, SavesSkinsOnlyInsideTheFolder) {
    using namespace perlin::screen::wardrobe_ui;
    namespace fs = std::filesystem;
    const auto root =
        fs::temp_directory_path() /
        ("perlin-skin-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    EXPECT_TRUE(fs::create_directory(root));
    using perlin::platform::SaveSkinCopy;
    EXPECT_FALSE(SaveSkinCopy(root, "../bad.png", "x"));
    EXPECT_FALSE(SaveSkinCopy(root, "empty.png", ""));
    EXPECT_TRUE(SaveSkinCopy(root, "skin.png", "first"));
    EXPECT_TRUE(SaveSkinCopy(root, "skin.png", "second"));
    EXPECT_EQ(perlin::file::Read(root / "skins/skin.png"), "first");
    EXPECT_EQ(perlin::file::Read(root / "skins/skin_2.png"), "second");
    fs::remove_all(root);
}

TEST(WardrobePanel, NamesAndLayout) {
    using namespace perlin::screen::wardrobe_ui;
    EXPECT_TRUE(ValidName("jeb_"));
    EXPECT_TRUE(ValidName("1234567890123456"));
    EXPECT_FALSE(ValidName(""));
    EXPECT_FALSE(ValidName("abc/def"));
    EXPECT_FALSE(ValidName("12345678901234567"));
    for (int w : {320, 426, 640, 960}) {
        int h = w * 9 / 16;
        Layout l(w, h);
        Panel panel;
        for (auto tool : l.tools) {
            EXPECT_FALSE(l.Click(panel, tool.x + 3, tool.y + 3, true, true));
            EXPECT_FALSE(l.Click(panel, tool.x + 3, tool.y + 3, false, true));
            EXPECT_TRUE(l.Click(panel, tool.x + 3, tool.y + 3, false, false));
            EXPECT_FALSE(l.Click(panel, tool.x + 3, tool.y + 3, true, true));
            EXPECT_FALSE(l.Click(panel, 0, 0, false, false));
        }
        EXPECT_GT(l.list.h, l.rowHeight);
        EXPECT_LT(l.list.x + l.list.w, l.stage.x);
        EXPECT_GT(l.preview.w, 0);
        EXPECT_LT(l.preview.y + l.preview.h, l.arms.y);
        EXPECT_GE(l.tabs[2].w, 58);
        Panel edit;
        edit.menu = Menu::Edit;
        Layout cape(w, h, &edit);
        EXPECT_EQ(cape.actions[0].y, cape.editStar.y + cape.editStar.h + 7);
        const int divider = (l.rowHeight - 3) / 2;
        EXPECT_EQ(l.IconY(0) + 6, divider - 8);
        EXPECT_TRUE(l.StarRect(0).Contains(l.list.x + l.list.w - 18, divider - 8));
        EXPECT_TRUE(l.EditRect(0).Contains(l.list.x + l.list.w - 35, divider - 8));
        EXPECT_EQ(l.tools[3].x + l.tools[3].w, l.list.x + l.list.w);
        EXPECT_LT(l.tools[2].x + l.tools[2].w, l.tools[3].x);
        EXPECT_LT(l.star.y + l.star.h, l.actions[2].y);
        for (auto menu : {Menu::SortBy, Menu::Arms}) {
            auto count = menu == Menu::SortBy ? 4 : 3;
            for (int i = 0; i < count; ++i) {
                Rect r = l.Choice(menu, i);
                EXPECT_GE(r.y, 0);
                EXPECT_LE(r.y + r.h, h);
                EXPECT_GE(r.x, 0);
                EXPECT_LE(r.x + r.w, w);
                EXPECT_TRUE(r.Contains(r.x, r.y));
                EXPECT_FALSE(r.Contains(r.x, r.y + r.h));
            }
        }
    }
}

TEST(WardrobePanel, RowsAreSorted) {
    using namespace perlin::screen::wardrobe_ui;
    Row a, b;
    a.path = a.label = "a";
    b.path = b.label = "b";
    a.width = 64;
    a.height = 64;
    b.height = 32;
    b.width = 64;
    b.modified = 10;
    b.favorite = true;
    EXPECT_TRUE(Before(a, b, Sort::Name));
    EXPECT_TRUE(Before(a, b, Sort::Resolution));
    EXPECT_TRUE(Before(b, a, Sort::Recent));
    EXPECT_TRUE(Before(b, a, Sort::Favorites));
    a.path.clear();
    EXPECT_TRUE(Before(a, b, Sort::Recent));
    EXPECT_TRUE(JavaSize(64, 32));
    EXPECT_TRUE(JavaSize(64, 64));
    EXPECT_FALSE(JavaSize(128, 128));
    Row hd = b;
    hd.width = hd.height = 128;
    Row owned = b, custom = b, none;
    owned.cape = custom.cape = none.cape = true;
    custom.local = true;
    EXPECT_FALSE(owned.BedrockOnly());
    EXPECT_TRUE(custom.BedrockOnly());
    EXPECT_TRUE(hd.BedrockOnly());
    for (auto sort : {Sort::Name, Sort::Resolution, Sort::Favorites, Sort::Recent}) {
        EXPECT_TRUE(Before(b, hd, sort));
        EXPECT_TRUE(Before(custom, owned, sort));
        EXPECT_TRUE(Before(none, owned, sort));
    }
}

TEST(WardrobePanel, RowsAreArrangedUnderHeadings) {
    using namespace perlin::screen::wardrobe_ui;
    Row a, b;
    a.path = a.label = "a";
    b.path = b.label = "b";
    a.width = 64;
    a.height = 64;
    b.height = 32;
    b.width = 64;
    b.modified = 10;
    b.favorite = true;
    Row hd = b;
    hd.width = hd.height = 128;
    Row owned = b, custom = b, none;
    owned.cape = custom.cape = none.cape = true;
    custom.local = true;
    View view;
    view.rows = {none, custom, owned};
    view.Arrange(40, false);
    EXPECT_EQ(view.total, 3);
    EXPECT_TRUE(view.rows[0].heading.empty());
    EXPECT_EQ(view.rows[1].heading, "Bedrock Only");
    EXPECT_EQ(view.rows[2].heading, "Default");
    for (int i = 0; i < view.total; ++i) {
        const auto& r = view.rows[i];
        EXPECT_EQ(view.HitRow(r.y), i);
        EXPECT_EQ(view.HitRow(r.y - 1), -1);
        EXPECT_EQ(view.HitRow(r.y + r.extent - 1), -1);
    }
    view.rows = {b, hd, custom, owned};
    view.Arrange(44, true);
    EXPECT_EQ(view.rows[0].heading, "Skins - ALL");
    EXPECT_EQ(view.rows[3].heading, "Capes - Default");
}

TEST(WardrobePanel, DefaultSkinsComeFirst) {
    using namespace perlin::screen::wardrobe_ui;
    Row a, b;
    a.path = a.label = "a";
    b.path = b.label = "b";
    a.width = 64;
    a.height = 64;
    b.height = 32;
    b.width = 64;
    b.modified = 10;
    b.favorite = true;
    Row hd = b;
    hd.width = hd.height = 128;
    Row owned = b, none;
    owned.cape = none.cape = true;
    Row steve, alex;
    steve.defaultRank = 1;
    alex.defaultRank = 2;
    Row noor = b;
    noor.defaultRank = 7;
    noor.favorite = true;
    for (auto order : {Sort::Recent, Sort::Name, Sort::Favorites, Sort::Resolution}) {
        std::vector<Row> skins = {noor, alex, hd, steve, b};
        std::stable_sort(skins.begin(), skins.end(), [&](const Row& l, const Row& r) {
            return Before(l, r, order);
        });
        EXPECT_FALSE(skins[0].Builtin());
        EXPECT_TRUE(skins[1].BedrockOnly());
        EXPECT_EQ(skins[2].defaultRank, 1);
        EXPECT_EQ(skins[3].defaultRank, 2);
        EXPECT_EQ(skins[4].defaultRank, 7);
    }
    EXPECT_FALSE(steve.Editable());
    EXPECT_FALSE(none.Editable());
    EXPECT_TRUE(owned.Editable());
    EXPECT_TRUE(hd.Editable());
}

TEST(WardrobePanel, RenamesAndDialogs) {
    using namespace perlin::screen::wardrobe_ui;
    Panel p;
    p.editKey = "cape:java/id";
    p.editName = "  New Name  ";
    p.Rename("Migrator");
    EXPECT_EQ(p.names.at(p.editKey), "New Name");
    p.editName = "Migrator";
    p.Rename("Migrator");
    EXPECT_TRUE(p.names.empty());
    p.menu = Menu::Player;
    Layout compact(320, 180, &p);
    EXPECT_EQ(compact.actions[0].y - compact.input.y, 26);
    p.lookupMessage = "Loading...";
    EXPECT_GT(Layout(320, 180, &p).dialog.h, compact.dialog.h);
    p.ready = true;
    EXPECT_EQ(Layout(320, 180, &p).dialog.h, 143);
    p.ClearResult();
    p.search = "red";
    p.focused = true;
    p.menu = Menu::Player;
    p.scroll = 30;
    p.Open(Tab::Capes);
    EXPECT_TRUE(p.search.empty());
    EXPECT_FALSE(p.focused);
    EXPECT_TRUE(p.capeTarget);
    EXPECT_EQ(p.scroll, 0);
    EXPECT_EQ(p.menu, Menu::Closed);
}

TEST(WardrobePanel, LookupsBelongToOneRequest) {
    using namespace perlin::screen::wardrobe_ui;
    Panel p;
    p.lookup = std::make_shared<Lookup>();
    auto first = p.lookup;
    p.pin = true;
    p.ready = true;
    p.ClearResult();
    EXPECT_FALSE(p.lookup);
    EXPECT_FALSE(p.ready);
    EXPECT_FALSE(p.pin);
    p.lookup = std::make_shared<Lookup>();
    first->finished.store(true);
    EXPECT_FALSE(p.lookup->finished.load());
}

TEST(WardrobePanel, CapeThumbnail) {
    using namespace perlin::screen::wardrobe_ui;
    std::vector<unsigned char> rgba(64 * 32 * 4);
    rgba[4 * 65] = 42;
    auto crop = CapeThumbnail(rgba, 64, 32);
    EXPECT_EQ(crop.width, 10);
    EXPECT_EQ(crop.height, 16);
    EXPECT_EQ(crop.pixels[0], 42);
    EXPECT_TRUE(CapeThumbnail({}, 64, 32).pixels.empty());
}
