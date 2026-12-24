#include "network/java/JavaInventory.hpp"
#include "network/java/JavaTeams.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaEnchants.hpp"
#include "network/java/JavaTarget.hpp"
#include "util/Log.hpp"
#include <gtest/gtest.h>
#include <iostream>
#include <sstream>
using namespace perlin::java;

namespace {
    Slot Item(int id, int count, int damage = 0) {
        Slot s;
        s.id = id;
        s.count = count;
        s.damage = damage;
        Writer w;
        WriteSlot(w, s);
        Reader r{w.bytes};
        EXPECT_TRUE(ReadSlot(r, s));
        EXPECT_EQ(r.Remaining(), 0);
        return s;
    }
    void NString(Writer& w, std::string_view s) {
        w.U16(s.size());
        for (char c : s)
            w.U8(c);
    }
}
TEST(JavaInventory189, ServerAddresses) {
    EXPECT_FALSE(IsTarget("localhost"));
    EXPECT_TRUE(IsTarget(" java://localhost"));
    EXPECT_EQ(Target("localhost", true), "java://localhost");
    EXPECT_EQ(Target("java://localhost", false), "localhost");
    EXPECT_EQ(StackLimit(387), 16);
    EXPECT_EQ(StackLimit(386), 1);
}

TEST(JavaInventory189, LogsUnconfirmedClicks) {
    Inventory inventory;
    inventory.window = 42;
    std::ostringstream captured;
    auto* previous = std::cout.rdbuf(captured.rdbuf());
    perlin::Log("java", "inventory confirmation timed out in window {}", inventory.window);
    std::cout.rdbuf(previous);
    EXPECT_EQ(captured.str(), "[java] inventory confirmation timed out in window 42\n");
}

TEST(JavaInventory189, BooksStack) {
    Inventory books;
    books.Set(0, 9, Item(387, 12));
    books.Set(0, 10, Item(387, 10));
    books.Click(9, 0, 0);
    books.Click(10, 0, 0);
    EXPECT_EQ(books.player[10].count, 16);
    EXPECT_EQ(books.cursor.count, 6);
}

TEST(JavaInventory189, EnchantmentNumbers) {
    constexpr int ids[] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  16, 17, 18, 19,
                           20, 21, 32, 33, 34, 35, 48, 49, 50, 51, 61, 62};
    constexpr int displayed[] = {0,  1,  2,  3,  4,  6,  8,  5,  7,  9,  10, 11, 12,
                                 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
    for (size_t i = 0; i < std::size(ids); ++i)
        EXPECT_EQ(DisplayEnchantIndex(ids[i]), displayed[i]);
    EXPECT_EQ(DisplayEnchantIndex(9), -1);
    EXPECT_EQ(DisplayEnchantIndex(70), -1);
}

TEST(JavaInventory189, ClicksMoveItems) {
    Inventory inv;
    EXPECT_EQ(inv.Size(), 45);
    EXPECT_EQ(inv.PlayerWire(36), 36);
    inv.Set(0, 36, Item(1, 11));
    auto clicked = inv.Click(36, 1, 0);
    EXPECT_EQ(clicked.count, 11);
    EXPECT_EQ(inv.cursor.count, 6);
    EXPECT_EQ(inv.player[36].count, 5);
    inv.Click(37, 1, 0);
    EXPECT_EQ(inv.player[37].count, 1);
    EXPECT_EQ(inv.cursor.count, 5);
    inv.Click(36, 0, 0);
    EXPECT_EQ(inv.player[36].count, 10);
    EXPECT_TRUE(Empty(inv.cursor));
    inv.Open(7, *DescribeWindow("minecraft:chest", 27));
    EXPECT_EQ(inv.Size(), 63);
    EXPECT_EQ(inv.PlayerWire(36), 54);
    EXPECT_EQ(inv.PlayerWire(9), 27);
    EXPECT_EQ(inv.PlayerWire(5), -1);
    EXPECT_TRUE(inv.Set(7, 0, Item(4, 32)));
    clicked = inv.Click(0, 0, 1);
    EXPECT_EQ(clicked.count, 32);
    EXPECT_TRUE(Empty(inv.container[0]));
    EXPECT_EQ(inv.player[44].count, 32);
    inv.Set(7, 1, Item(4, 12));
    inv.Click(1, 0, 0);
    inv.Click(-999, 0, 5);
    inv.Click(2, 1, 5);
    inv.Click(3, 1, 5);
    inv.Click(4, 1, 5);
    inv.Click(-999, 2, 5);
    EXPECT_EQ(inv.container[2].count, 4);
    EXPECT_EQ(inv.container[3].count, 4);
    EXPECT_EQ(inv.container[4].count, 4);
    EXPECT_TRUE(Empty(inv.cursor));
    inv.Set(7, 1, Item(5, 3));
    clicked = inv.Click(1, 0, 0);
    auto packet = inv.ClickPacket(1, 0, 0, clicked, 0x1234);
    Reader pr{packet.bytes};
    Slot wire;
    EXPECT_EQ(pr.U8(), 7);
    EXPECT_EQ(pr.U16(), 1);
    EXPECT_EQ(pr.U8(), 0);
    EXPECT_EQ(pr.U16(), 0x1234);
    EXPECT_EQ(pr.U8(), 0);
    EXPECT_TRUE(ReadSlot(pr, wire));
    EXPECT_EQ(wire.id, 5);
    EXPECT_EQ(wire.count, 3);
    EXPECT_EQ(pr.Remaining(), 0);
    inv.Click(-999, 1, 0);
    EXPECT_EQ(inv.cursor.count, 2);
    inv.Close();
    EXPECT_EQ(inv.Size(), 45);
    EXPECT_EQ(inv.player[44].count, 32);
    EXPECT_TRUE(Empty(inv.cursor));
    inv.Set(0, 9, Item(310, 1));
    inv.Click(9, 0, 1);
    EXPECT_EQ(inv.player[5].id, 310);
    EXPECT_TRUE(Empty(inv.player[9]));
    EXPECT_TRUE(inv.Set(-2, 0, Item(1, 3)));
    EXPECT_EQ(inv.player[36].count, 3);
    EXPECT_TRUE(inv.Set(-2, 39, Item(310, 1)));
    EXPECT_EQ(inv.player[5].id, 310);
    EXPECT_FALSE(inv.Set(99, 0, Item(1, 1)));
    EXPECT_FALSE(inv.SetAll(0, std::vector<Slot>(44)));
}

TEST(JavaInventory189, DescribesNamedItems) {
    Writer n;
    n.U16(276);
    n.U8(1);
    n.U16(0);
    n.U8(10);
    NString(n, "");
    n.U8(10);
    NString(n, "display");
    n.U8(8);
    NString(n, "Name");
    NString(n, "Custom Sword");
    n.U8(9);
    NString(n, "Lore");
    n.U8(8);
    n.U32(1);
    NString(n, "One line");
    n.U8(3);
    NString(n, "color");
    n.U32(0x112233);
    n.U8(0);
    n.U8(9);
    NString(n, "ench");
    n.U8(10);
    n.U32(1);
    n.U8(2);
    NString(n, "id");
    n.U16(16);
    n.U8(2);
    NString(n, "lvl");
    n.U16(5);
    n.U8(0);
    n.U8(0);
    Reader nr{n.bytes};
    Slot named;
    EXPECT_TRUE(ReadSlot(nr, named));
    auto desc = DescribeSlot(named);
    EXPECT_EQ(desc.name, "Custom Sword");
    EXPECT_EQ(desc.lore, std::vector<std::string>{"One line"});
    EXPECT_EQ(desc.color, 0x112233);
    EXPECT_EQ(desc.enchants, (std::vector<std::pair<int, int>>{{16, 5}}));
    Writer copy;
    WriteSlot(copy, named);
    EXPECT_EQ(copy.bytes, n.bytes);
    EXPECT_FALSE(SameStack(named, Item(276, 1)));
}

TEST(JavaInventory189, ShulkerBoxesListTheirContents) {
    Writer box;
    const auto tag = [&](uint8_t type, const char* key) {
        box.U8(type);
        NString(box, key);
    };
    box.U16(233);
    box.U8(1);
    box.U16(0);
    tag(10, "");
    tag(10, "BlockEntityTag");
    tag(9, "Items");
    box.U8(10);
    box.U32(1);
    tag(8, "id");
    NString(box, "minecraft:wool");
    tag(1, "Count");
    box.U8(12);
    tag(2, "Damage");
    box.U16(14);
    for (int depth = 0; depth < 3; ++depth) {
        box.U8(0);
    }
    Reader reader{box.bytes};
    Slot shulker;
    EXPECT_TRUE(ReadSlot(reader, shulker));
    const auto contents = DescribeSlot(shulker).contents;
    ASSERT_EQ(contents.size(), 1);
    EXPECT_EQ(contents[0].id, "minecraft:wool");
    EXPECT_EQ(contents[0].count, 12);
    EXPECT_EQ(contents[0].damage, 14);
    EXPECT_TRUE(contents[0].name.empty());
}

TEST(JavaInventory189, TeamsFormatNames) {
    Writer tw;
    tw.String("team");
    tw.U8(0);
    tw.String("Team");
    tw.String("[R] ");
    tw.String(" !");
    tw.U8(0);
    tw.String("always");
    tw.U8(12);
    tw.Var(2);
    tw.String("Player");
    tw.String("Line");
    Reader tr{tw.bytes};
    TeamUpdate t;
    TeamBook book;
    EXPECT_TRUE(ReadTeam(tr, t));
    book.Apply(t);
    EXPECT_EQ(book.Format("Line"), "[R] Line !");
    EXPECT_EQ(book.Find("Player")->color, 12);
    TeamUpdate remove;
    remove.id = "team";
    remove.mode = 4;
    remove.members = {"Line"};
    book.Apply(remove);
    EXPECT_EQ(book.Format("Line"), "Line");
    remove.mode = 1;
    book.Apply(remove);
    EXPECT_FALSE(book.Find("Player"));
    tw.bytes.pop_back();
    Reader bad{tw.bytes};
    EXPECT_FALSE(ReadTeam(bad, t));
}

TEST(JavaInventory189, LegacyText) {
    EXPECT_EQ(ChatText(R"({"text":"Hello","color":"green","extra":[{"text":"!","color":"red"}]})"), "\xc2\xa7"
                                                                                                    "aHello"
                                                                                                    "\xc2\xa7"
                                                                                                    "c!");
    EXPECT_EQ(ChatText(R"({"translate":"chat.type.text","with":["Steve","Hello"]})"), "<Steve> Hello");
    EXPECT_EQ(ChatText(R"({"text":"A","bold":true,"extra":[{"text":"B","bold":false}]})"), "\xc2\xa7"
                                                                                           "f\xc2\xa7"
                                                                                           "lA\xc2\xa7"
                                                                                           "r\xc2\xa7"
                                                                                           "fB");
    EXPECT_EQ(ChatText(R"({"translate":"death.attack.player.item","with":["Steve","Alex","Sword"]})"),
              "Steve was slain by Alex using Sword");
    EXPECT_EQ(ChatText(R"({"translate":"multiplayer.player.joined.renamed","with":["New","Old"]})"),
              "New (formerly known as Old) joined the game");
    EXPECT_EQ(ChatText(R"({"translate":"commands.message.display.incoming","with":["Alex","Hello"]})"),
              "Alex whispers to you: Hello");
    EXPECT_EQ(ChatText(R"({"translate":"commands.generic.permission","color":"red"})"),
              "\xc2\xa7"
              "cYou do not have permission to use this command.");
    EXPECT_EQ(
        ChatText(
            R"({"translate":"chat.type.admin","with":["Server",{"translate":"commands.op.success","with":["notchvues"]}]})"),
        "[Server: Made notchvues a server operator]");
    EXPECT_EQ(ChatText(R"({"translate":"gameMode.changed","with":[{"translate":"gameMode.creative"}]})"),
              "Your game mode has been updated to Creative Mode");
    EXPECT_EQ(ChatText(R"({"translate":"example.key","fallback":"%2$s %% %1$s","with":["A","B"]})"), "B % A");
    EXPECT_EQ(ChatText(R"({"translate":"gameMode.survival","fallback":"wrong"})"), "Survival Mode");
    auto legacy = LegacyDisplayText("\xc2\xa7"
                                    "9\xc2\xa7"
                                    "nA\xc2\xa7"
                                    "mB\xc2\xa7"
                                    "cC");
    EXPECT_EQ(legacy, "\xc2\xa7"
                      "~\xc2\xa7"
                      "}A\xc2\xa7"
                      "{B\xc2\xa7"
                      "r\xc2\xa7"
                      "cC");
    EXPECT_EQ(LegacyDisplayText(legacy), legacy);
}

TEST(JavaInventory189, ChatActions) {
    auto rich = ReadRichChat(
        R"({"text":"Visit ","extra":[{"text":"the site","color":"aqua","clickEvent":{"action":"open_url","value":"https://example.com/page"},"extra":[{"text":" now","bold":true}]}]})");
    ASSERT_EQ(rich.actions.size(), 2);
    EXPECT_EQ(rich.text.substr(rich.actions[0].begin, rich.actions[0].end - rich.actions[0].begin),
              "the site");
    EXPECT_EQ(rich.actions[0].command, "url:https://example.com/page");
    EXPECT_EQ(rich.actions[1].command, rich.actions[0].command);
    rich = ReadRichChat(R"({"text":"Go","clickEvent":{"action":"run_command","value":"/spawn"}})");
    ASSERT_EQ(rich.actions.size(), 1);
    EXPECT_EQ(rich.actions[0].command, "java:run:/spawn");
    rich = ReadRichChat(R"({"text":"Suggest","clickEvent":{"action":"suggest_command","value":"/help "}})");
    ASSERT_EQ(rich.actions.size(), 1);
    EXPECT_EQ(rich.actions[0].command, "java:suggest:/help ");
    for (const auto* badUrl : {"file:///private", "javascript:alert(1)", "https://example.com/ bad"}) {
        rich = ReadRichChat(
            std::string("{\"text\":\"bad\",\"clickEvent\":{\"action\":\"open_url\",\"value\":\"") + badUrl +
            "\"}}");
        EXPECT_TRUE(rich.actions.empty());
    }
    rich = ReadRichChat(
        R"({"text":"","extra":[{"text":"A","hoverEvent":{"action":"show_text","value":{"text":"Line 1\nLine 2","color":"red"}},"extra":[{"text":"B","bold":true},{"text":"C","hoverEvent":{"action":"show_text","contents":"other"},"insertion":"Name"}]},{"text":"D"}]})");
    ASSERT_EQ(rich.actions.size(), 3);
    ASSERT_TRUE(rich.actions[0].hover);
    EXPECT_EQ(rich.actions[1].hover, rich.actions[0].hover);
    EXPECT_TRUE(rich.actions[0].command.empty());
    EXPECT_EQ(rich.actions[0].hover->text, "\xc2\xa7"
                                           "cLine 1\nLine 2");
    EXPECT_EQ(rich.actions[2].hover->text, "other");
    EXPECT_EQ(rich.actions[2].insertion, "Name");
    // An empty text removes the hover of the parent.
    rich = ReadRichChat(
        R"([{"text":"A","hoverEvent":{"action":"show_text","value":"x"}},{"text":"B","hoverEvent":{"action":"show_text","value":""}}])");
    ASSERT_EQ(rich.actions.size(), 1);
    EXPECT_EQ(rich.text.substr(0, rich.actions[0].end), "A");
    rich = ReadRichChat(
        R"json({"text":"[Sword]","hoverEvent":{"action":"show_item","value":{"text":"{id:\"minecraft:diamond_sword\",Count:1b,tag:{ench:[0:{lvl:5s,id:16s},1:{lvl:2s,id:20s}],display:{Name:\"Say \\\"hi\\\", {all}\",Lore:[0:\"One\",1:\"Two: 2\"]}},Damage:3s}"}}})json");
    ASSERT_EQ(rich.actions.size(), 1);
    ASSERT_TRUE(rich.actions[0].hover);
    {
        const auto& item = *rich.actions[0].hover;
        EXPECT_EQ(item.item, "minecraft:diamond_sword");
        EXPECT_EQ(item.damage, 3);
        const auto& ench = item.tag.Find("ench")->ArrayOrEmpty();
        ASSERT_EQ(ench.size(), 2);
        EXPECT_EQ(ench[1].Find("id")->IntegerOr(), 20);
        EXPECT_EQ(ench[0].Find("lvl")->IntegerOr(), 5);
        const auto* display = item.tag.Find("display");
        EXPECT_EQ(display->Find("Name")->StringOrEmpty(), "Say \"hi\", {all}");
        ASSERT_EQ(display->Find("Lore")->ArrayOrEmpty().size(), 2);
        EXPECT_EQ(display->Find("Lore")->ArrayOrEmpty()[1].StringOrEmpty(), "Two: 2");
    }
    rich = ReadRichChat(
        R"json({"text":"x","hoverEvent":{"action":"show_item","contents":{"id":"minecraft:bow","count":1,"tag":"{Enchantments:[{id:\"minecraft:power\",lvl:3s}],ids:[I;1,2]}"}}})json");
    EXPECT_EQ(rich.actions[0].hover->item, "minecraft:bow");
    EXPECT_EQ(rich.actions[0].hover->tag.Find("Enchantments")->ArrayOrEmpty().size(), 1);
    EXPECT_EQ(rich.actions[0].hover->tag.Find("ids")->ArrayOrEmpty().size(), 2);
    // Broken or endlessly nested tags show nothing.
    for (const std::string& tag :
         {std::string("{id:\\\"a\\\",tag:{"), std::string("{id:") + std::string(5000, '[')}) {
        rich = ReadRichChat(R"({"text":"x","hoverEvent":{"action":"show_item","value":")" + tag + "\"}}");
        EXPECT_EQ(rich.text, "x");
        EXPECT_TRUE(rich.actions.empty());
    }
    rich = ReadRichChat(R"({"text":"Copy","clickEvent":{"action":"copy_to_clipboard","value":"code"}})");
    ASSERT_EQ(rich.actions.size(), 1);
    EXPECT_EQ(rich.actions[0].command, "java:copy:code");
    EXPECT_EQ(ItemName(373, 0x4001), "minecraft:splash_potion");
    EXPECT_EQ(ItemName(373, 1), "minecraft:potion");
}

TEST(JavaInventory189, TeamsHideNameTags) {
    TeamBook book;
    TeamUpdate alpha;
    alpha.id = "alpha";
    alpha.members = {"Player", "Friend"};
    alpha.visibility = "hideForOtherTeams";
    alpha.flags = 2;
    book.Apply(alpha);
    TeamUpdate beta;
    beta.id = "beta";
    beta.members = {"Other"};
    book.Apply(beta);
    EXPECT_TRUE(book.NameVisible("Player", "Friend", false));
    EXPECT_TRUE(book.NameVisible("Player", "Friend", true));
    EXPECT_FALSE(book.NameVisible("Player", "Other", false));
    EXPECT_FALSE(book.NameVisible("Player", "Other", true));
    alpha.mode = 2;
    alpha.visibility = "hideForOwnTeam";
    book.Apply(alpha);
    EXPECT_FALSE(book.NameVisible("Player", "Friend", false));
    EXPECT_TRUE(book.NameVisible("Player", "Other", false));
    alpha.visibility = "never";
    book.Apply(alpha);
    EXPECT_FALSE(book.NameVisible("Player", "Other", false));
    alpha.visibility = "always";
    alpha.flags = 0;
    book.Apply(alpha);
    EXPECT_FALSE(book.NameVisible("Player", "Friend", true));
}
