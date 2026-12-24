// Java 1.8.9 client-behaviour fixtures: movement packet selection, Container.slotClick,
// PlayerControllerMP predictions, SRV answers and lenient decoding of server packets.
#include "client/features/interaction/MinedBlock.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaInventory.hpp"
#include "network/java/JavaMovement.hpp"
#include "network/java/JavaPlayState.hpp"
#include "network/java/JavaSrv.hpp"
#include "network/java/JavaTeams.hpp"
#include "network/java/JavaWorldEvents.hpp"
#include "network/java/1.8.9/ActorSizes.hpp"
#include "world/movement/java/1.8.9/AimedBounds.hpp"
#include "world/movement/java/1.8.9/Interaction.hpp"
#include "world/movement/java/InteractionRules.hpp"
#include "world/movement/java/Placement.hpp"
#include <gtest/gtest.h>
#include <map>
#include <tuple>

using namespace perlin::java;
namespace {
    namespace physics = perlin::physics;
    static const auto& rules = physics::interact::java189Rules;

    Slot Item(int id, int count, int damage = 0) {
        return MakeStack(id, count, damage);
    }
}

TEST(Java189Controller, SendsOnlyWhatChanged) {
    // Payloads serialized by the 1.8.9 client JAR (3870888a), without packet IDs or framing.
    const auto verify = [](PositionLook pose, bool ground, uint32_t id, const Bytes& payload) {
        MovementEncoder encoder;
        Writer packet;
        EXPECT_EQ(encoder.Encode(pose, ground, packet), id)
            << "movement packet matches the Java 1.8.9 serializer";
        EXPECT_EQ(packet.bytes, payload);
    };
    verify({}, true, 0x03, Bytes{0x01});
    verify({{-12.125, 64.5, 23.75}}, false, 0x04,
           Bytes{0xc0, 0x28, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x50, 0x20, 0x00, 0x00,
                 0x00, 0x00, 0x00, 0x40, 0x37, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
    verify({{}, -720.25f, 12.5f}, true, 0x05, Bytes{0xc4, 0x34, 0x10, 0x00, 0x41, 0x48, 0x00, 0x00, 0x01});
    verify({{-12.125, 64.5, 23.75}, -720.25f, 12.5f}, false, 0x06,
           Bytes{0xc0, 0x28, 0x40, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x50, 0x20,
                 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x37, 0xc0, 0x00, 0x00, 0x00,
                 0x00, 0x00, 0xc4, 0x34, 0x10, 0x00, 0x41, 0x48, 0x00, 0x00, 0x00});

    MovementEncoder e;
    PositionLook p{{10.5, 64, -3.25}, 0, 0, 0};
    Writer w;
    // A new EntityPlayerSP reports from (0, 0, 0) with zero rotation.
    EXPECT_EQ(e.Encode(p, false, w), 0x04) << "first tick sends position only when rotation is zero";
    EXPECT_EQ(w.bytes.size(), 25);
    w = {};
    p.yaw = 90;
    EXPECT_EQ(e.Encode(p, false, w), 0x05) << "rotation only";
    EXPECT_EQ(w.bytes.size(), 9);
    w = {};
    EXPECT_EQ(e.Encode(p, true, w), 0x03) << "ground only";
    EXPECT_EQ(w.bytes.size(), 1);
    // Sub-threshold movement is not reported and does not move the reference point.
    p.position[0] += 0.02;
    w = {};
    EXPECT_EQ(e.Encode(p, true, w), 0x03) << "0.02 block move below 9e-4";
    p.position[0] += 0.02;
    w = {};
    EXPECT_EQ(e.Encode(p, true, w), 0x04) << "accumulated 0.04 block move reported";
    for (int i = 0; i < 20; ++i) {
        w = {};
        EXPECT_EQ(e.Encode(p, true, w), 0x03) << "stationary tick";
    }
    w = {};
    EXPECT_EQ(e.Encode(p, true, w), 0x04) << "position resent after 20 stationary ticks";
    // S08 does not touch the reported values: the next tick reports the new position.
    p.position = {500.5, 70, 500.5};
    p.yaw = 90;
    w = {};
    EXPECT_EQ(e.Encode(p, false, w), 0x04) << "post-teleport tick reports position";
    Writer steer;
    WriteSteer(steer, 0.98f, -0.294f, true, true);
    EXPECT_EQ(steer.bytes, (Bytes{0x3f, 0x7a, 0xe1, 0x48, 0xbe, 0x96, 0x87, 0x2b, 0x03}))
        << "C0C matches the Java 1.8.9 serializer";
    Reader sr{steer.bytes};
    EXPECT_EQ(sr.F32(), 0.98f) << "C0C layout";
    EXPECT_EQ(sr.F32(), -0.294f);
    EXPECT_EQ(sr.U8(), 3);
    EXPECT_FALSE(sr.Remaining());
    Writer look;
    WriteLook(look, -720.25f, 12.5f, false);
    Reader lr{look.bytes};
    EXPECT_EQ(lr.F32(), -720.25f) << "C05 keeps unwrapped yaw";
    EXPECT_EQ(lr.F32(), 12.5f);
    EXPECT_EQ(lr.U8(), 0);
}

TEST(Java189Controller, ContainerClicks) {
    { // Shift-clicking the 2x2 crafting result repeats until a matrix slot empties.
        perlin::java::Inventory inv;
        for (int i = 1; i <= 4; ++i)
            inv.player[i] = Item(5, 2);
        inv.player[0] = Item(58, 1);
        const Slot r = inv.Click(0, 0, 1);
        EXPECT_EQ(r.id, 58) << "shift craft returns the first result";
        EXPECT_EQ(r.count, 1);
        EXPECT_EQ(inv.player[44].id, 58) << "two crafting tables in the last hotbar slot";
        EXPECT_EQ(inv.player[44].count, 2);
        for (int i = 0; i <= 4; ++i)
            EXPECT_TRUE(Empty(inv.player[i])) << "matrix and result consumed";
    }
    { // InventoryCraftResult gives the whole stack even on a right click.
        perlin::java::Inventory inv;
        inv.player[1] = Item(5, 2);
        inv.player[3] = Item(5, 2);
        inv.player[0] = Item(280, 4);
        const Slot r = inv.Click(0, 1, 0);
        EXPECT_EQ(r.count, 4) << "right click takes the whole result";
        EXPECT_EQ(inv.cursor.id, 280);
        EXPECT_EQ(inv.cursor.count, 4);
        EXPECT_EQ(inv.player[1].count, 1) << "result recomputed";
        EXPECT_EQ(inv.player[3].count, 1);
        EXPECT_EQ(inv.player[0].count, 4);
        inv.Click(0, 0, 0);
        EXPECT_EQ(inv.cursor.count, 8) << "result merges into cursor";
        EXPECT_TRUE(Empty(inv.player[1]));
        EXPECT_TRUE(Empty(inv.player[0]));
    }
    { // Number key on a chest slot with an occupied hotbar slot (1.8.9 mode 2).
        perlin::java::Inventory inv;
        inv.player[36] = Item(1, 10);
        inv.Open(3, *DescribeWindow("minecraft:chest", 27));
        inv.container[0] = Item(264, 1);
        const Slot r = inv.Click(0, 0, 2);
        EXPECT_TRUE(Empty(r)) << "mode 2 returns no stack";
        EXPECT_TRUE(Empty(inv.container[0])) << "old hotbar item goes to the first empty inventory slot";
        EXPECT_EQ(inv.player[36].id, 264);
        EXPECT_EQ(inv.player[37].id, 1);
        EXPECT_EQ(inv.player[37].count, 10);
        EXPECT_EQ(inv.action, 0) << "new window starts its own transaction counter";
        EXPECT_EQ(inv.Size(), 63);
    }
    { // Double click collects matching stacks, skipping full ones on the first pass.
        perlin::java::Inventory inv;
        inv.cursor = Item(1, 10);
        inv.player[9] = Item(1, 20);
        inv.player[10] = Item(1, 64);
        inv.player[36] = Item(1, 5);
        inv.Click(11, 0, 6);
        EXPECT_EQ(inv.cursor.count, 64) << "PICKUP_ALL order and passes";
        EXPECT_TRUE(Empty(inv.player[9]));
        EXPECT_TRUE(Empty(inv.player[36]));
        EXPECT_EQ(inv.player[10].count, 35);
    }
    { // ContainerFurnace.transferStackInSlot.
        perlin::java::Inventory inv;
        inv.Open(4, *DescribeWindow("minecraft:furnace", 3));
        inv.player[36] = Item(15, 3);
        inv.player[37] = Item(263, 5);
        inv.player[38] = Item(3, 7);
        inv.player[39] = Item(280, 2);
        inv.Click(30, 0, 1);
        inv.Click(31, 0, 1);
        inv.Click(32, 0, 1);
        EXPECT_EQ(inv.container[0].id, 15) << "ore to input, coal to fuel";
        EXPECT_EQ(inv.container[1].id, 263);
        EXPECT_EQ(inv.player[9].id, 3) << "other hotbar items go to the main inventory";
        EXPECT_EQ(inv.player[9].count, 7);
        const Slot stick = inv.Click(33, 0, 1);
        EXPECT_TRUE(Empty(stick)) << "fuel with an occupied fuel slot does not move";
        EXPECT_EQ(inv.player[39].id, 280);
        inv.player[40] = Item(14, 1);
        EXPECT_TRUE(Empty(inv.Click(34, 0, 1))) << "smeltable with an occupied input does not move";
        EXPECT_EQ(inv.player[40].id, 14);
        inv.player[41] = Item(325, 1);
        inv.cursor = inv.player[41];
        inv.player[41] = {};
        inv.container[1] = {};
        inv.Click(1, 0, 0);
        EXPECT_EQ(inv.container[1].id, 325) << "an empty bucket fits the fuel slot";
    }
    { // Brewing and enchanting shift-click targets.
        perlin::java::Inventory inv;
        inv.Open(5, *DescribeWindow("minecraft:brewing_stand", 4));
        inv.player[36] = Item(373, 1, 16);
        inv.player[37] = Item(372, 4);
        inv.Click(31, 0, 1);
        inv.Click(32, 0, 1);
        EXPECT_EQ(inv.container[0].id, 373) << "potion to bottle slot, wart to ingredient";
        EXPECT_EQ(inv.container[3].id, 372);
        inv.Open(6, *DescribeWindow("minecraft:enchanting_table", 2));
        inv.player[36] = Item(351, 10, 4);
        inv.player[37] = Item(276, 1);
        inv.Click(29, 0, 1);
        inv.Click(30, 0, 1);
        EXPECT_EQ(inv.container[1].count, 10) << "lapis and item slots";
        EXPECT_EQ(inv.container[0].id, 276);
        EXPECT_TRUE(Empty(inv.player[37]));
    }
    { // Armor: only ItemArmor is shift-equipped, pumpkins can still be placed by hand.
        perlin::java::Inventory inv;
        inv.player[9] = Item(86, 1);
        inv.Click(9, 0, 1);
        EXPECT_EQ(inv.player[36].id, 86) << "pumpkin shift-click goes to the hotbar";
        EXPECT_TRUE(Empty(inv.player[5]));
        inv.Click(36, 0, 0);
        inv.Click(5, 0, 0);
        EXPECT_EQ(inv.player[5].id, 86) << "pumpkin fits the helmet slot";
        EXPECT_TRUE(Empty(inv.cursor));
        inv.player[10] = Item(310, 1);
        inv.Click(10, 0, 1);
        EXPECT_EQ(inv.player[36].id, 310) << "helmet with an occupied head slot goes to the hotbar";
        EXPECT_EQ(inv.player[5].id, 86);
    }
    { // Drag splitting: even split floors, right drag places one each.
        perlin::java::Inventory inv;
        inv.cursor = Item(1, 10);
        inv.Click(-999, 0, 5);
        inv.Click(9, 1, 5);
        inv.Click(10, 1, 5);
        inv.Click(11, 1, 5);
        inv.Click(-999, 2, 5);
        EXPECT_EQ(inv.player[9].count, 3) << "even split remainder";
        EXPECT_EQ(inv.player[11].count, 3);
        EXPECT_EQ(inv.cursor.count, 1);
        inv.cursor = Item(1, 10);
        inv.Click(-999, 4, 5);
        inv.Click(12, 5, 5);
        inv.Click(13, 5, 5);
        inv.Click(-999, 6, 5);
        EXPECT_EQ(inv.player[12].count, 1) << "right drag";
        EXPECT_EQ(inv.player[13].count, 1);
        EXPECT_EQ(inv.cursor.count, 8);
        inv.Click(-999, 8, 5);
        inv.Click(14, 9, 5);
        inv.Click(-999, 10, 5);
        EXPECT_TRUE(Empty(inv.player[14])) << "creative drag needs creative mode";
        EXPECT_EQ(inv.cursor.count, 8);
        inv.Click(-999, 8, 5, true);
        inv.Click(14, 9, 5, true);
        inv.Click(-999, 10, 5, true);
        EXPECT_EQ(inv.player[14].count, 64)
            << "creative drag places full stacks and the remainder goes negative";
        EXPECT_TRUE(Empty(inv.cursor));
    }
    { // Throwing and the clicked-stack value.
        perlin::java::Inventory inv;
        inv.player[20] = Item(4, 5);
        EXPECT_TRUE(Empty(inv.Click(20, 0, 4))) << "Q drops one";
        EXPECT_EQ(inv.player[20].count, 4);
        inv.Click(20, 1, 4);
        EXPECT_TRUE(Empty(inv.player[20])) << "ctrl-Q drops the stack";
        inv.player[21] = Item(4, 3);
        const Slot before = inv.Click(21, 0, 0);
        EXPECT_EQ(before.count, 3) << "pickup returns the stack before";
        EXPECT_TRUE(Empty(inv.player[21]));
        EXPECT_EQ(inv.cursor.count, 3);
    }
    { // A player container keeps counting across opened windows.
        perlin::java::Inventory inv;
        inv.action = 7;
        inv.Open(9, *DescribeWindow("minecraft:hopper", 5));
        inv.action = 2;
        inv.Close();
        EXPECT_EQ(inv.action, 7) << "closing a window restores the player container counter";
        inv.ResetPlayer();
        EXPECT_EQ(inv.action, 0) << "a new player entity resets the counter and inventory";
        EXPECT_TRUE(Empty(inv.player[36]));
        EXPECT_FALSE(DescribeWindow("minecraft:unknown", 0))
            << "unknown typed windows with slots open as chests";
        EXPECT_EQ(DescribeWindow("minecraft:unknown", 9)->kind, WindowKind::Chest);
    }
}

TEST(Java189Controller, ReadsServiceRecords) {
    Writer m;
    m.U16(0x1234);
    m.U16(0x8180);
    m.U16(1);
    m.U16(1);
    m.U16(0);
    m.U16(0);
    for (std::string_view label : {"_minecraft", "_tcp", "example", "com"}) {
        m.U8(static_cast<uint8_t>(label.size()));
        for (char c : label)
            m.U8(static_cast<uint8_t>(c));
    }
    m.U8(0);
    m.U16(33);
    m.U16(1);
    m.U16(0xc00c);
    m.U16(33);
    m.U16(1);
    m.U32(300);
    m.U16(2 + 2 + 2 + 3 + 2);
    m.U16(0);
    m.U16(5);
    m.U16(25570);
    m.U8(2);
    m.U8('m');
    m.U8('c');
    m.U16(0xc000 | 28);
    const auto srv = ParseSrvAnswer(m.bytes);
    ASSERT_TRUE(srv) << "SRV target with a compressed name";
    EXPECT_EQ(srv->first, "mc.example.com");
    EXPECT_EQ(srv->second, 25570);
    m.bytes.resize(m.bytes.size() - 3);
    EXPECT_FALSE(ParseSrvAnswer(m.bytes)) << "truncated SRV answer";
}

TEST(Java189Controller, MiningRestartsOnAnotherTarget) {
    perlin::interaction::MinedBlock mined{.at = {3, 70, 5}, .tool = Item(278, 1, 4)};
    EXPECT_TRUE(mined.continues({3, 70, 5}, Item(278, 1, 9))) << "wear does not change the tool";
    EXPECT_FALSE(mined.continues({3, 70, 5}, Item(279, 1, 4))) << "another tool or block starts again";
    EXPECT_FALSE(mined.continues({3, 71, 5}, Item(278, 1, 4)));
    EXPECT_FALSE(mined.continues({3, 70, 5}, {})) << "an empty hand starts again";
    mined.at.y = physics::interact::java1201Rules.forgottenY;
    EXPECT_FALSE(mined.continues({3, -1, 5}, Item(278, 1, 4))) << "1.20.1 has blocks at height -1";
}

TEST(Java189Controller, PredictsUsesOnTheClient) {
    using physics::interact::InteractSucceeds;
    using physics::java189::AttackKnocksBack;
    using physics::java189::PickRadius;
    EXPECT_TRUE(rules.BlockActivates(54 << 4, 0, 0, true, false)) << "chest and iron door";
    EXPECT_TRUE(rules.BlockActivates(71 << 4, 0, 0, true, false));
    EXPECT_TRUE(rules.BlockActivates(85 << 4, 1, 0, true, false))
        << "fences accept every right click on the client";
    EXPECT_FALSE(rules.BlockActivates(84 << 4, 0, 0, true, false));
    EXPECT_TRUE(rules.BlockActivates((84 << 4) | 1, 0, 0, true, false));
    EXPECT_FALSE(rules.BlockActivates(1 << 4, 0, 0, true, false)) << "stone and redstone ore";
    EXPECT_FALSE(rules.BlockActivates(73 << 4, 0, 0, true, false));
    EXPECT_TRUE(rules.BlockActivates(46 << 4, 259, 0, true, false)) << "TNT and flint";
    EXPECT_FALSE(rules.BlockActivates(46 << 4, 1, 0, true, false));
    EXPECT_FALSE(rules.BlockActivates(93 << 4, 0, 0, false, false))
        << "adventure players cannot change repeaters";
    EXPECT_TRUE(rules.StartsUsing(276, 0, 20, false, false, false))
        << "sword, bow without arrows, creative bow";
    EXPECT_FALSE(rules.StartsUsing(261, 0, 20, false, false, false));
    EXPECT_TRUE(rules.StartsUsing(261, 0, 20, true, true, false));
    EXPECT_FALSE(rules.StartsUsing(297, 0, 20, false, false, false))
        << "food needs hunger, golden apples do not, creative cannot eat";
    EXPECT_TRUE(rules.StartsUsing(297, 0, 19, false, false, false));
    EXPECT_TRUE(rules.StartsUsing(322, 0, 20, false, false, false));
    EXPECT_FALSE(rules.StartsUsing(297, 0, 10, true, true, false));
    EXPECT_FALSE(rules.StartsUsing(373, 16385, 20, false, false, false));
    EXPECT_TRUE(rules.StartsUsing(373, 8193, 20, false, false, false));
    EXPECT_EQ(rules.PlacedState(53, 0, 1, 0.f, 0.f), ((53 << 4) | 2)) << "stairs facing and half";
    EXPECT_EQ(rules.PlacedState(53, 0, 2, 0.7f, 90.f), ((53 << 4) | 1 | 4));
    EXPECT_EQ(rules.PlacedState(44, 3, 1, 0.f, 0.f), ((44 << 4) | 3)) << "slab halves";
    EXPECT_EQ(rules.PlacedState(44, 3, 4, 0.6f, 0.f), ((44 << 4) | 11));
    EXPECT_EQ(rules.PlacedState(17, 2, 5, 0.f, 0.f), ((17 << 4) | 6)) << "log axis and wool colour";
    EXPECT_EQ(rules.PlacedState(35, 14, 1, 0.f, 0.f), ((35 << 4) | 14));
    const auto air = [](int, int, int) -> uint16_t {
        return 0;
    };
    const auto stone = [](int, int y, int) -> uint16_t {
        return y == 63 ? 1 << 4 : 0;
    };
    const auto dirt = [](int, int y, int) -> uint16_t {
        return y == 63 ? 3 << 4 : 0;
    };
    EXPECT_FALSE(rules.CanPlaceAt(50, 0, 64, 0, 1, air)) << "torch support";
    EXPECT_TRUE(rules.CanPlaceAt(50, 0, 64, 0, 1, stone));
    EXPECT_FALSE(rules.CanPlaceAt(38, 0, 64, 0, 1, stone)) << "flower soil";
    EXPECT_TRUE(rules.CanPlaceAt(38, 0, 64, 0, 1, dirt));
    EXPECT_TRUE(rules.Replaceable(31 << 4)) << "tall grass and one snow layer are replaceable";
    EXPECT_FALSE(rules.Replaceable(38 << 4));
    EXPECT_TRUE(rules.Replaceable(78 << 4));
    EXPECT_FALSE(rules.Replaceable((78 << 4) | 1));
    EXPECT_TRUE(InteractSucceeds("minecraft:villager", false, false, false, 0, 0, false, false))
        << "villager trades unless sneaking";
    EXPECT_FALSE(InteractSucceeds("minecraft:villager", false, false, true, 0, 0, false, false));
    EXPECT_FALSE(InteractSucceeds("minecraft:player", true, false, false, 0, 276, false, false))
        << "players never consume the click";
    EXPECT_TRUE(InteractSucceeds("minecraft:cow", false, false, false, 0, 325, false, false));
    EXPECT_TRUE(AttackKnocksBack("minecraft:zombie", true)) << "player targets";
    EXPECT_FALSE(AttackKnocksBack("minecraft:zombie", false));
    EXPECT_TRUE(AttackKnocksBack("minecraft:fireball", false))
        << "only a deflectable fireball triggers attacker slowdown";
    EXPECT_FALSE(AttackKnocksBack("minecraft:small_fireball", false));
    EXPECT_FALSE(AttackKnocksBack("minecraft:wither_skull", false));
    for (auto type : {"minecraft:arrow", "minecraft:snowball", "minecraft:egg", "minecraft:small_fireball",
                      "minecraft:ender_pearl", "minecraft:wither_skull", "minecraft:eye_of_ender_signal",
                      "minecraft:splash_potion", "minecraft:xp_bottle", "minecraft:fireworks_rocket",
                      "minecraft:fishing_hook", "minecraft:xp_orb"})
        EXPECT_FALSE(PickRadius(type)) << "non-collidable entities cannot intercept a click";
    EXPECT_EQ(PickRadius("minecraft:fireball"), 1.0) << "collidable targets use their Java collision border";
    EXPECT_EQ(PickRadius("minecraft:player"), double(.1f));
    EXPECT_TRUE(PickRadius("minecraft:tnt"));
    EXPECT_TRUE(PickRadius("minecraft:falling_block"));
}

TEST(Java189Controller, TextLimits) {
    EXPECT_EQ(Utf16Length("a\xc3\xa9\xf0\x9f\x98\x80"), 4) << "UTF-16 length";
    EXPECT_TRUE(LooseUuid("069a79f4-44e9-4726-a5be-fca90e38aaf5")) << "UUID.fromString shapes";
    EXPECT_FALSE(LooseUuid("069a79f444e94726a5befca90e38aaf5"));
    EXPECT_FALSE(LooseUuid("zz-1-1-1-1"));
    EXPECT_EQ(*OutgoingChat("  hi\xc2\xa7"
                            "cthere\x01  "),
              "hicthere")
        << "chat strips illegal characters and trims";
    EXPECT_EQ(OutgoingChat(std::string(150, 'a'))->size(), 100) << "chat is cut to 100 units";
    EXPECT_FALSE(OutgoingChat("   "));
    EXPECT_LE(OutgoingChat(std::string(60, 'a') + std::string(30, '\xf0'))->size(), 400)
        << "multi-byte limit";
}

TEST(Java189Controller, ToleratesBrokenPluginAndTeamPackets) {
    TeamBook book;
    TeamUpdate create;
    create.id = "t";
    create.mode = 0;
    create.prefix = "[A]";
    create.members = {"x"};
    book.Apply(create);
    TeamUpdate again = create;
    again.prefix = "[B]";
    again.members = {"y"};
    book.Apply(again);
    EXPECT_EQ(book.Format("x"), "[A]x") << "creating an existing team changes nothing";
    EXPECT_FALSE(book.Find("y"));
    TeamUpdate update;
    update.id = "missing";
    update.mode = 2;
    book.Apply(update);
    EXPECT_FALSE(book.teams.contains("missing")) << "updating a missing team changes nothing";
    TeamUpdate add;
    add.id = "t";
    add.mode = 3;
    add.members = {"y", "z"};
    book.Apply(add);
    TeamUpdate remove;
    remove.id = "t";
    remove.mode = 4;
    remove.members = {"y", "nobody", "z"};
    book.Apply(remove);
    EXPECT_FALSE(book.Find("y")) << "removal stops at a player not on the team";
    EXPECT_TRUE(book.Find("z"));

    PluginState plugins;
    std::string channels = "fabric-screen-handler-api-v1:open_screen";
    channels.push_back('\0');
    channels += "bungeecord:main";
    Bytes raw(channels.begin(), channels.end());
    Reader reg{raw};
    EXPECT_TRUE(plugins.Read("REGISTER", reg)) << "long channel names do not fail REGISTER";
    EXPECT_EQ(plugins.channels.size(), 2);
    Bytes junk = {0xff, 0xff, 0xff};
    Reader brand{junk};
    EXPECT_TRUE(plugins.Read("MC|Brand", brand)) << "an unreadable brand is consumed";
    EXPECT_FALSE(brand.Remaining());

    WorldBorder border;
    Writer w;
    w.Var(3);
    w.F64(9e9);
    w.F64(-9e9);
    w.F64(1e12);
    w.F64(-5);
    w.U8(0);
    w.Var(0);
    w.Var(0x7fffffff);
    w.Var(5);
    Reader r{w.bytes};
    EXPECT_TRUE(border.Read(r, WorldBorder::Clock::time_point{})) << "border clamps values";
    EXPECT_EQ(border.x, 3.0e7);
    EXPECT_EQ(border.limit, 1);

    Writer particle;
    particle.U32(77);
    particle.U8(0);
    for (int i = 0; i < 7; ++i)
        particle.F32(0);
    particle.U32(0);
    Reader pr{particle.bytes};
    ParticleBurst burst;
    EXPECT_TRUE(ReadParticleBurst(pr, burst)) << "unknown particle ids are barriers";
    EXPECT_EQ(burst.id, 35);
}

TEST(Java189Controller, BlocksReactToAClickBeforeTheServerAnswers) {
    using namespace physics::interact;
    std::map<std::tuple<int, int, int>, uint16_t> blocks;
    PlacementWorld world;
    world.state = [&](Cell cell) {
        const auto found = blocks.find({cell.x, cell.y, cell.z});
        return found == blocks.end() ? uint16_t{0} : found->second;
    };
    const auto click = [&](int id, int meta, float yaw = 0, int held = -1, bool hungry = false) {
        blocks[{0, 1, 0}] = BlockState(id, meta);
        const auto changes = ActivatedBlocks(world, {0, 1, 0}, held, yaw, hungry);
        return changes.empty() ? -1 : static_cast<int>(changes.front().state);
    };
    EXPECT_EQ(click(64, 1), BlockState(64, 5)) << "the lower half of a door";
    EXPECT_EQ(click(64, 8), -1) << "an upper half without a lower one";
    blocks[{0, 0, 0}] = BlockState(64, 6);
    blocks[{0, 1, 0}] = BlockState(64, 9);
    const auto door = ActivatedBlocks(world, {0, 1, 0}, -1, 0, false);
    ASSERT_EQ(door.size(), 1u);
    EXPECT_EQ(door[0].at, (Cell{0, 0, 0}));
    EXPECT_EQ(door[0].state, BlockState(64, 2));
    EXPECT_EQ(click(71, 0), -1) << "iron doors wait for the server";
    EXPECT_EQ(click(167, 0), -1);
    EXPECT_EQ(click(96, 11), BlockState(96, 15));
    EXPECT_EQ(click(107, 0, 0), BlockState(107, 4)) << "south";
    EXPECT_EQ(click(107, 0, 180), BlockState(107, 6)) << "a gate opens away from the player";
    EXPECT_EQ(click(107, 0, 90), BlockState(107, 4));
    EXPECT_EQ(click(107, 4, 180), BlockState(107, 0));
    EXPECT_EQ(click(77, 1), BlockState(77, 9));
    EXPECT_EQ(click(77, 9), -1);
    EXPECT_EQ(click(69, 1), -1) << "levers wait for the server";
    EXPECT_EQ(click(93, 13), BlockState(93, 1));
    EXPECT_EQ(click(149, 2), BlockState(149, 6));
    EXPECT_EQ(click(92, 0, 0, -1, true), BlockState(92, 1));
    EXPECT_EQ(click(92, 6, 0, -1, true), 0);
    EXPECT_EQ(click(92, 0), -1) << "a full player leaves the cake";
    EXPECT_EQ(click(46, 0, 0, 259), 0);
}

TEST(Java189Controller, MiningSpeedsMatchTheClient) {
    using namespace physics::interact;
    const auto progress = [](int id, const char* item) {
        MiningConditions conditions;
        conditions.item = item;
        conditions.onGround = true;
        return rules.MiningProgress(static_cast<uint16_t>(id << 4), conditions, {});
    };
    EXPECT_EQ(progress(98, "diamond_pickaxe"), 8.0f / 1.5f / 30.0f) << "stone bricks";
    EXPECT_EQ(progress(33, "diamond_pickaxe"), 1.0f / 0.5f / 30.0f) << "no tool helps with a piston";
    EXPECT_EQ(progress(144, ""), 1.0f / 30.0f) << "a mob head";
    EXPECT_EQ(progress(84, "iron_axe"), 6.0f / 2.0f / 30.0f) << "a jukebox";
    EXPECT_EQ(progress(60, ""), 1.0f / 0.6f / 30.0f) << "farmland";
    EXPECT_EQ(progress(107, ""), 1.0f / 2.0f / 30.0f) << "a fence gate";
    EXPECT_EQ(progress(103, "iron_sword"), 1.5f / 1.0f / 30.0f) << "a melon";
    EXPECT_EQ(progress(81, "iron_sword"), 1.0f / 0.4f / 30.0f) << "a cactus";
}

TEST(Java189Controller, ChestsShareTheBoxOfTheLastOneAimedAt) {
    constexpr int chest = 54, anvil = 145;
    physics::java189::AimedBounds bounds;
    const auto alone = [](int, int) {
        return 0;
    };
    const auto chestToTheEast = [](int dx, int) {
        return dx == 1 ? chest << 4 : 0;
    };
    EXPECT_EQ(bounds.of(chest)->x1, 0.9375);
    bounds.remember(chest << 4, chestToTheEast);
    EXPECT_EQ(bounds.of(chest)->x1, 1.0);
    EXPECT_EQ(bounds.of(146)->x1, 0.9375) << "trapped chests have their own";
    bounds.remember(1 << 4, alone);
    EXPECT_EQ(bounds.of(chest)->x1, 1.0) << "stone changes nothing";
    bounds.remember(chest << 4, alone);
    EXPECT_EQ(bounds.of(chest)->x1, 0.9375);
    EXPECT_EQ(bounds.of(anvil)->x0, 0.0) << "a full cube until one is aimed at";
    bounds.remember(anvil << 4, alone);
    EXPECT_EQ(bounds.of(anvil)->x0, 0.125);
    EXPECT_FALSE(bounds.of(1));
}

TEST(Java189Controller, MobsHaveTheSizesOf189) {
    EXPECT_EQ(v189::SizeOf("minecraft:spider"), std::pair(1.4f, 0.9f));
    EXPECT_EQ(v189::SizeOf("minecraft:zombie"), std::pair(0.6f, 1.95f));
    EXPECT_EQ(v189::SizeOf("minecraft:unknown"), std::pair(0.0f, 0.0f));
}
