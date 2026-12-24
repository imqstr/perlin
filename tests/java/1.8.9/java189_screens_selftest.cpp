// Java 1.8.9 screens the client drives itself: NBT and book payloads, anvil names, beacon
// buttons, villager trades, enchanting checks, the creative lists, and the placement and
// activation rules of PlayerControllerMP.onPlayerRightClick.
#include "network/java/1.8.9/JavaCreative189.hpp"
#include "network/java/JavaWindows.hpp"
#include "world/movement/java/InteractionRules.hpp"
#include "client/systems/text/JavaFont189.hpp"

#include <gtest/gtest.h>
#include <map>

using namespace perlin::java;
namespace {
    static const auto& rules = perlin::physics::interact::java189Rules;
}

TEST(Java189Screens, NbtAndBooks) {
    Nbt tag = Nbt::MakeCompound();
    Nbt pages = Nbt::MakeList(Nbt::String);
    pages.list.push_back(Nbt::MakeString("hello"));
    pages.list.push_back(Nbt::MakeString("caf\xC3\xA9 \xF0\x9F\x98\x80"));
    tag.Set("pages", pages);
    tag.Set("generation", [] {
        Nbt n;
        n.type = Nbt::Int;
        n.i = 1;
        return n;
    }());
    const Slot book = EncodeSlot(386, 1, 0, &tag);
    const auto back = SlotNbt(book);
    ASSERT_TRUE(back) << "NBT round trip through a slot";
    EXPECT_EQ(*back, tag);
    EXPECT_EQ(ToModifiedUtf8(std::string("\0", 1)), std::vector<uint8_t>({0xC0, 0x80}))
        << "modified UTF-8 null";
    EXPECT_EQ(ToModifiedUtf8("\xF0\x9F\x98\x80").size(), 6)
        << "supplementary characters are two 3-byte surrogates";
    EXPECT_EQ(FromModifiedUtf8(ToModifiedUtf8("\xF0\x9F\x98\x80")), "\xF0\x9F\x98\x80")
        << "surrogates decode back";

    BookState b = ReadBook(book);
    EXPECT_TRUE(b.editable) << "writable book pages";
    ASSERT_EQ(b.pages.size(), 2);
    EXPECT_EQ(b.pages[0], "hello");
    EXPECT_FALSE(BookPayload(b, false, "Steve")) << "an unmodified book sends nothing";
    b.pages = {"one", "", ""};
    b.modified = true;
    auto edit = BookPayload(b, false, "Steve");
    ASSERT_TRUE(edit) << "edit channel";
    EXPECT_EQ(edit->first, "MC|BEdit");
    Slot sent;
    Reader in{edit->second};
    EXPECT_TRUE(ReadSlot(in, sent)) << "edited book stays writable";
    EXPECT_EQ(sent.id, 386);
    auto sentTag = SlotNbt(sent);
    ASSERT_TRUE(sentTag) << "trailing empty pages are dropped";
    ASSERT_EQ(sentTag->Find("pages")->list.size(), 1);
    EXPECT_NE(sentTag->Find("generation"), nullptr) << "other tags are kept";
    b.title = "  My Book ";
    auto sign = BookPayload(b, true, "Steve");
    ASSERT_TRUE(sign) << "sign channel";
    EXPECT_EQ(sign->first, "MC|BSign");
    Reader in2{sign->second};
    EXPECT_TRUE(ReadSlot(in2, sent)) << "signing turns the book into a written book";
    EXPECT_EQ(sent.id, 387);
    sentTag = SlotNbt(sent);
    EXPECT_EQ(sentTag->Find("title")->s, "My Book") << "title trimmed, author set";
    EXPECT_EQ(sentTag->Find("author")->s, "Steve");
    EXPECT_EQ(sentTag->Find("pages")->list[0].s, "{\"text\":\"one\"}") << "signed pages are text components";
    EXPECT_EQ(TextComponentJson("a<b\""), "{\"text\":\"a\\u003cb\\\"\"}") << "Gson escapes html characters";
}

TEST(Java189Screens, Anvil) {
    AnvilName a;
    a.shown = a.text = "Diamond Sword";
    EXPECT_TRUE(AnvilPayloadName(a, true).empty()) << "an unchanged name of an unnamed item is sent empty";
    a.text = "Blade";
    EXPECT_EQ(AnvilPayloadName(a, true), "Blade") << "a new name is sent";
    a.customName = true;
    a.text = a.shown = "Named";
    EXPECT_EQ(AnvilPayloadName(a, true), "Named") << "a custom name is sent as is";
    EXPECT_EQ(FilterTyped("a\xC2\xA7"
                          "b\x7f"
                          "c",
                          30),
              "abc")
        << "section sign and DEL are filtered";
    EXPECT_EQ(FilterTyped("abcdef", 3), "abc") << "field length";
}

TEST(Java189Screens, Beacon) {
    auto none = BeaconButtons(0, 0, 0);
    EXPECT_EQ(none.size(), 6) << "level 0 disables every power";
    EXPECT_TRUE(std::ranges::none_of(none, [](const BeaconButton& b) {
        return b.enabled;
    })) << "level 0 disables every power";
    auto full = BeaconButtons(4, 1, 1);
    ASSERT_EQ(full.size(), 7) << "the primary upgrade button appears with a primary";
    EXPECT_EQ(full.back().effect, 1) << "primary upgrade selected when secondary == primary";
    EXPECT_EQ(full.back().tier, 3);
    EXPECT_TRUE(full.back().selected);
    EXPECT_EQ(full[0].x, 76 - 23) << "first speed button position";
    EXPECT_EQ(full[0].y, 22);
    EXPECT_EQ(full[5].x, 167 - 23) << "regeneration button position";
    EXPECT_EQ(full[5].y, 47);
    const auto payload = BeaconPayload(1, 10);
    ASSERT_EQ(payload.size(), 8) << "MC|Beacon is two ints";
    EXPECT_EQ(payload[3], 1);
    EXPECT_EQ(payload[7], 10);
}

TEST(Java189Screens, Trades) {
    Writer w;
    w.U8(2);
    WriteSlot(w, MakeStack(388, 1, 0));
    WriteSlot(w, MakeStack(264, 1, 0));
    w.U8(0);
    w.U8(0);
    w.U32(0);
    w.U32(7);
    WriteSlot(w, MakeStack(388, 3, 0));
    WriteSlot(w, MakeStack(276, 1, 0));
    w.U8(1);
    WriteSlot(w, MakeStack(264, 2, 0));
    w.U8(1);
    w.U32(7);
    w.U32(7);
    std::vector<Trade> list;
    Reader in{w.bytes};
    EXPECT_TRUE(ReadTrades(in, list)) << "MC|TrList recipes";
    ASSERT_EQ(list.size(), 2);
    EXPECT_TRUE(list[1].hasSecond);
    EXPECT_TRUE(list[1].Disabled());
    int used = -1;
    Slot out = MerchantResult(list, MakeStack(388, 5, 0), {}, 0, used);
    EXPECT_EQ(out.id, 264) << "first matching recipe sells";
    EXPECT_EQ(used, 0);
    out = MerchantResult(list, {}, MakeStack(388, 5, 0), 0, used);
    EXPECT_EQ(out.id, 264) << "an empty first slot takes the second";
    out = MerchantResult(list, MakeStack(388, 5, 0), MakeStack(264, 2, 0), 1, used);
    EXPECT_TRUE(perlin::java::Empty(out)) << "a disabled recipe sells nothing";
    Slot a = MakeStack(388, 5, 0), b;
    EXPECT_TRUE(DoTrade(list[0], a, b)) << "doTrade takes the price";
    EXPECT_EQ(a.count, 4);
}

TEST(Java189Screens, Enchanting) {
    Inventory inv;
    inv.Open(3, {WindowKind::Enchanting, 2});
    inv.container[0] = MakeStack(276, 1, 0);
    inv.container[1] = MakeStack(351, 2, 4);
    inv.property[0] = 5;
    inv.property[1] = 20;
    inv.property[2] = 30;
    EXPECT_TRUE(CanEnchant(inv, 0, 10, false)) << "level and lapis suffice";
    EXPECT_FALSE(CanEnchant(inv, 2, 40, false)) << "three lapis needed for the third option";
    EXPECT_FALSE(CanEnchant(inv, 1, 10, false)) << "level requirement";
    EXPECT_TRUE(CanEnchant(inv, 2, 0, true)) << "creative ignores cost";
    EXPECT_TRUE(Enchantable(MakeStack(340, 1, 0))) << "single books only";
    EXPECT_FALSE(Enchantable(MakeStack(340, 2, 0)));
    inv.container[0] = MakeStack(1, 1, 0);
    inv.property[4] = 7;
    ClearEnchantOffers(inv);
    EXPECT_EQ(inv.property[0], 0) << "offers cleared for an unenchantable item";
    EXPECT_EQ(inv.property[4], -1);
}

TEST(Java189Screens, Creative) {
    using namespace creative189;
    EXPECT_EQ(kTabs[0].count, 158) << "building blocks and inventory tab sizes";
    EXPECT_EQ(kTabs[11].count, 0);
    EXPECT_EQ(kTabs[5].count, 678) << "search lists every item";
    EXPECT_EQ(kEntries[kTabs[0].first].id, 1) << "stone comes first";
    EXPECT_EQ(kEntries[kTabs[0].first].meta, 0);
    EXPECT_EQ(std::string(DisplayName(5, 0)), "Oak Wood Planks") << "1.8.9 display names";
    // ContainerCreative: shift on a hotbar slot deletes it, drags only reach the hotbar.
    Inventory menu;
    menu.Open(255, {WindowKind::Creative, 45});
    menu.player[36] = MakeStack(1, 64, 0);
    menu.Click(45 + 27, 0, 1, true);
    EXPECT_TRUE(perlin::java::Empty(menu.player[36])) << "shift click deletes a hotbar stack";
    menu.cursor = MakeStack(4, 10, 0);
    menu.Click(-999, 0, 5, true);
    menu.Click(3, 1, 5, true);
    menu.Click(45 + 27, 1, 5, true);
    menu.Click(45 + 28, 1, 5, true);
    menu.Click(-999, 2, 5, true);
    EXPECT_TRUE(perlin::java::Empty(menu.container[3])) << "drags skip tab slots";
    EXPECT_EQ(menu.player[36].count, 5);
    EXPECT_EQ(menu.player[37].count, 5);
}

TEST(Java189Screens, Placement) {
    std::map<std::tuple<int, int, int>, uint16_t> world;
    const auto get = [&](int x, int y, int z) {
        auto it = world.find({x, y, z});
        return it == world.end() ? uint16_t(0) : it->second;
    };
    const auto set = [&](int x, int y, int z, int id, int meta = 0) {
        world[{x, y, z}] = static_cast<uint16_t>(id << 4 | meta);
    };
    set(0, 63, 0, 2);
    EXPECT_FALSE(rules.CanPlaceAt(32, 0, 64, 0, 1, get)) << "dead bushes need sand, clay or dirt";
    set(0, 63, 0, 12);
    EXPECT_TRUE(rules.CanPlaceAt(32, 0, 64, 0, 1, get)) << "dead bush on sand";
    EXPECT_FALSE(rules.CanPlaceAt(83, 0, 64, 0, 1, get)) << "reeds need water beside the ground";
    set(1, 63, 0, 9);
    EXPECT_TRUE(rules.CanPlaceAt(83, 0, 64, 0, 1, get)) << "reeds beside water";
    EXPECT_TRUE(rules.CanPlaceAt(81, 0, 64, 0, 1, get)) << "cactus on sand";
    set(1, 64, 0, 1);
    EXPECT_FALSE(rules.CanPlaceAt(81, 0, 64, 0, 1, get)) << "cactus with a solid neighbour";
    world.clear();
    set(0, 63, 0, 1);
    set(1, 63, 0, 1);
    set(2, 63, 0, 1);
    set(3, 63, 0, 1);
    set(1, 64, 0, 54);
    EXPECT_TRUE(rules.CanPlaceAt(54, 0, 64, 0, 1, get)) << "a chest beside a single chest";
    set(2, 64, 0, 54);
    EXPECT_FALSE(rules.CanPlaceAt(54, 0, 64, 0, 1, get)) << "no chest beside a double chest";
    set(5, 64, 0, 81);
    EXPECT_FALSE(rules.CanPlaceAt(63, 4, 64, 0, 1, get)) << "no signs beside cactus";
    EXPECT_TRUE(rules.CanPlaceAt(175, 0, 64, 5, 1, [&](int x, int y, int z) {
        return y == 63 ? uint16_t(2 << 4) : get(x, y, z);
    })) << "double plant on grass under air";
    EXPECT_TRUE(rules.CanPlaceAt(
        39, 9, 64, 9, 1,
        [&](int, int y, int) {
            return y == 63 ? uint16_t(1 << 4) : uint16_t(0);
        },
        4))
        << "mushrooms need light below 13 off mycelium";
    EXPECT_FALSE(rules.CanPlaceAt(
        39, 9, 64, 9, 1,
        [&](int, int y, int) {
            return y == 63 ? uint16_t(1 << 4) : uint16_t(0);
        },
        15))
        << "mushrooms need light below 13 off mycelium";
    EXPECT_TRUE(rules.BlockActivates(63 << 4, -1, 0, true, false)) << "signs activate on the client";
    EXPECT_FALSE(rules.BlockActivates(137 << 4, -1, 0, true, false))
        << "command blocks need creative and the tile entity";
    EXPECT_TRUE(rules.BlockActivates(137 << 4, -1, 0, true, true, true));
    EXPECT_FALSE(rules.BlockActivates(137 << 4, -1, 0, true, true, false));
    EXPECT_FALSE(rules.BlockActivates(140 << 4, 38, 0, true, false, true, false))
        << "a filled flower pot does not take a plant";
    EXPECT_TRUE(rules.block(93).box) << "repeaters collide";
    EXPECT_EQ(rules.block(93).box->y1, 0.125);
    EXPECT_FALSE(rules.block(176).box) << "banners do not collide";
    EXPECT_TRUE(rules.block(78).replaceable);
    EXPECT_FALSE(rules.block(144).solid);
}

TEST(Java189Screens, Font) {
    using perlin::ui::font189::CharWidth;
    EXPECT_EQ(CharWidth(' '), 4) << "ascii widths";
    EXPECT_EQ(CharWidth('A'), 6);
    EXPECT_EQ(CharWidth('l'), 3);
    EXPECT_EQ(CharWidth('i'), 2);
    EXPECT_EQ(CharWidth(0x25AC), 4) << "a bold Hypixel bar of 64 is exactly 320 wide";
    EXPECT_EQ(CharWidth(0xA7), 0) << "section sign";
}
