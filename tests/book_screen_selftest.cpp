#include "client/screen/screens/books/BookLayout.hpp"
#include "client/systems/multiplayer/ItemNbtInfo.hpp"
#include "client/systems/resources/JavaPack.hpp"
#include "network/java/JavaChat.hpp"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <random>

using namespace perlin;
using namespace perlin::book;

namespace {
    std::vector<uint8_t> BookTag(bool network, bool compound) {
        std::vector<uint8_t> data{10};
        auto text = [&](std::string_view s) {
            data.push_back(static_cast<uint8_t>(s.size()));
            if (!network)
                data.push_back(0);
            data.insert(data.end(), s.begin(), s.end());
        };
        auto stringTag = [&](std::string_view key, std::string_view value) {
            data.push_back(8);
            text(key);
            text(value);
        };
        text("");
        stringTag("title", "A book");
        stringTag("author", "Alex");
        data.push_back(9);
        text("pages");
        data.push_back(compound ? 10 : 8);
        if (network)
            data.push_back(4); // zigzag int 2
        else
            data.insert(data.end(), {2, 0, 0, 0});
        if (compound) {
            stringTag("text", "Hello\n\nWorld");
            stringTag("photoName", "photo-1");
            data.push_back(0);
            stringTag("text", "Second");
            data.push_back(0);
        } else {
            text("Hello\n\nWorld");
            text("Second");
        }
        data.push_back(0);
        return data;
    }
}

TEST(BookScreen, ReadsPagesFromNbt) {
    for (bool network : {false, true})
        for (bool compound : {false, true}) {
            const auto bytes = BookTag(network, compound);
            const auto nbt = ParseItemNbt(bytes, true);
            EXPECT_TRUE(nbt.ok);
            EXPECT_EQ(nbt.bookTitle, "A book");
            EXPECT_EQ(nbt.bookAuthor, "Alex");
            ASSERT_EQ(nbt.bookPages.size(), 2) << "page text and blank lines";
            EXPECT_EQ(nbt.bookPages[0].text, "Hello\n\nWorld");
            EXPECT_EQ(nbt.bookPages[1].text, "Second");
            if (nbt.bookPages.size() == 2)
                EXPECT_EQ(nbt.bookPages[0].photo, compound ? std::string("photo-1") : std::string())
                    << "photo tag roundtrip";
            EXPECT_TRUE(ParseItemNbt(bytes).ok) << "ordinary inventory scan skips book payload";
            EXPECT_TRUE(ParseItemNbt(bytes).bookPages.empty());
            for (size_t n = 4; n < bytes.size(); ++n) {
                auto truncated = bytes;
                truncated.resize(n);
                EXPECT_FALSE(ParseItemNbt(truncated, true).ok) << "truncated book cannot be published";
            }
        }
}

TEST(BookScreen, TextLimitsDependOnTheEdition) {
    EXPECT_TRUE(ValidText(std::string(255, 'x'), PageLimit(Edition::Java), true, false));
    EXPECT_FALSE(ValidText(std::string(256, 'x'), PageLimit(Edition::Java), true, false))
        << "Java page overflow";
    EXPECT_TRUE(ValidText(std::string(256, 'x'), PageLimit(Edition::Bedrock), true, true));
    EXPECT_TRUE(ValidText("\xf0\x9f\x98\x80", 2, true, false)) << "supplementary Unicode counts as two units";
    EXPECT_FALSE(ValidText("\xf0\x9f\x98\x80", 1, true, false));
    for (auto bad : {"\xc0\xaf", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe2\x82", "\x01"})
        EXPECT_FALSE(ValidText(bad, 256, true, true)) << "reject invalid encoding and controls";
    EXPECT_TRUE(ValidText("\xc2\xa7"
                          "aGreen\n",
                          256, true, true))
        << "edition-specific formatting";
    EXPECT_FALSE(ValidText("\xc2\xa7"
                           "aGreen",
                           255, true, false));
    EXPECT_FALSE(ValidTitle("  ", Edition::Java)) << "title constraints";
    EXPECT_FALSE(ValidTitle("a\nb", Edition::Bedrock));
    EXPECT_TRUE(ValidTitle("Book", Edition::Java));
}

TEST(BookScreen, RejectsForeignEdits) {
    Document original{42, Edition::Bedrock, true, {}, {}, {{"abc", "photo-1", {}}}};
    auto modified = original;
    modified.pages[0].text = "changed";
    EXPECT_TRUE(ValidEdit(original, modified, false)) << "existing photo metadata retained on text edit";
    modified.pages[0].photo = "invented";
    EXPECT_FALSE(ValidEdit(original, modified, false)) << "unknown photo not introduced";
    modified = original;
    ++modified.token;
    EXPECT_FALSE(ValidEdit(original, modified, false)) << "reject stale document";
    modified = original;
    modified.pages.push_back({});
    TrimNewBlankPages(modified.pages, original.pages.size());
    EXPECT_EQ(modified.pages, original.pages) << "no artificial empty pages transmitted";
}

TEST(BookScreen, EditsReproduceTheRequestedPages) {
    std::mt19937 rng(47189);
    const auto randomPage = [&] {
        return Page{std::to_string(rng() % 12), rng() % 4 == 0 ? "photo" : "", {}};
    };
    for (int trial = 0; trial < 12000; ++trial) {
        std::vector<Page> before, after;
        for (unsigned n = rng() % 51; n; --n)
            before.push_back(randomPage());
        after = before;
        for (unsigned n = rng() % 16; n; --n) {
            const unsigned op = rng() % 4;
            if (op == 0 && after.size() < 50)
                after.insert(after.begin() + rng() % (after.size() + 1), randomPage());
            else if (!after.empty()) {
                const size_t index = rng() % after.size();
                if (op == 1)
                    after.erase(after.begin() + index);
                else if (op == 2)
                    std::swap(after[index], after[rng() % after.size()]);
                else
                    after[index] = randomPage();
            }
        }
        auto actual = before;
        bool valid = true;
        for (const auto& e : PlanEdits(before, after)) {
            if (e.kind == EditKind::Add && e.index <= actual.size())
                actual.insert(actual.begin() + e.index, e.page);
            else if (e.index >= actual.size()) {
                valid = false;
                break;
            } else if (e.kind == EditKind::Delete)
                actual.erase(actual.begin() + e.index);
            else if (e.kind == EditKind::Replace)
                actual[e.index] = e.page;
            else if (e.kind == EditKind::Swap && e.other < actual.size())
                std::swap(actual[e.index], actual[e.other]);
            else {
                valid = false;
                break;
            }
        }
        EXPECT_TRUE(valid) << "edit operations reproduce requested page list exactly";
        EXPECT_EQ(actual, after);
        EXPECT_TRUE(PlanEdits(before, before).empty()) << "unmodified book emits no Bedrock edits";
    }
}

TEST(BookScreen, LaysOutRichJavaPages) {
    const auto rich = java::ReadBookPage(
        R"({"text":"First\n\n","extra":[{"text":"Go","color":"dark_green","bold":true,"clickEvent":{"action":"change_page","value":"2"}},{"text":"!"}]})");
    Page page{rich.text, {}, {}};
    for (const auto& action : rich.actions)
        page.actions.push_back({action.begin, action.end, action.command});
    const auto measure = [](const std::string&, bool) {
        return 1.f;
    };
    const auto layout = ui::booklayout::Wrap(page, 100, measure);
    ASSERT_EQ(layout.lines.size(), 3) << "preserve explicit empty line";
    EXPECT_EQ(layout.lines[1].first, layout.lines[1].last);
    EXPECT_EQ(layout.glyphs.front().color, 0) << "default Java book text is black";
    int linked = 0;
    for (const auto& g : layout.glyphs)
        if (g.action >= 0) {
            ++linked;
            EXPECT_TRUE(g.bold) << "formatted clickable page glyphs";
            EXPECT_EQ(g.color, 0x00aa00);
            EXPECT_EQ(page.actions[g.action].value, "java:page:2");
        }
    EXPECT_EQ(linked, 2) << "only linked glyphs have action";
}

TEST(BookScreen, LayoutWrapsWords) {
    const auto measure = [](const std::string&, bool) {
        return 1.f;
    };
    const auto numericPage =
        java::ReadBookPage(R"({"text":"Go","clickEvent":{"action":"change_page","value":2}})");
    ASSERT_EQ(numericPage.actions.size(), 1) << "legacy numeric page targets";
    EXPECT_EQ(numericPage.actions[0].command, "java:page:2");
    EXPECT_EQ(ui::booklayout::Wrap({"one two", {}, {}}, 4, measure).lines.size(), size_t(2))
        << "word wrapping";
    EXPECT_EQ(ui::booklayout::Wrap({"\n", {}, {}}, 4, measure).lines.size(), size_t(2))
        << "trailing blank line";
}

TEST(BookScreen, AtlasKeepsItsResolution) {
    const auto sources = javapack::Sources("textures/ui/screen_book.png");
    ASSERT_FALSE(sources.empty()) << "Java pack book atlas alias";
    EXPECT_TRUE(sources.front().path.ends_with("textures/gui/book.png"));
    if (!sources.empty())
        for (int resolution : {256, 512, 1024}) {
            Texture sheet;
            sheet.width = sheet.height = resolution;
            sheet.pixels.resize(size_t(resolution) * resolution * 4, 0x7f);
            Texture crop;
            EXPECT_TRUE(javapack::Crop(sheet, sources.front(), crop))
                << "HD book atlas crop preserves resolution";
            EXPECT_EQ(crop.width, resolution * 3 / 4);
            EXPECT_EQ(crop.height, crop.width);
        }
}

TEST(BookScreen, ModernSprites) {
    for (auto name : {"book_prev", "book_next", "book_prev_hi", "book_next_hi"}) {
        const auto arrows = javapack::Sources(std::string("textures/ui/screen_") + name);
        ASSERT_GE(arrows.size(), 2) << "modern sprite and legacy arrow sheet";
        EXPECT_THAT(arrows.front().path, testing::HasSubstr("/sprites/widget/page_"));
        EXPECT_TRUE(arrows.back().path.ends_with("/gui/book.png"));
    }
}
