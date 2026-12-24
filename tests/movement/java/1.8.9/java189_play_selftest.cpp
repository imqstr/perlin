#include "../PlayerRig.hpp"
#include "network/java/JavaPlayState.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
using namespace perlin;
using namespace perlin::java;

namespace {
    void NbtText(Writer& w, std::string_view s) {
        w.U16(static_cast<uint16_t>(s.size()));
        w.Raw(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(s.data()), s.size()));
    }
    void VLong(Writer& w, uint64_t x) {
        do {
            auto b = uint8_t(x & 127);
            x >>= 7;
            w.U8(b | (x ? 128 : 0));
        } while (x);
    }
    struct Air : physics::World {
        physics::BlockShape Query(int, int, int) const override {
            return {};
        }
    };
}
TEST(Java189Play, ReadsNbt) {
    Writer w;
    w.U8(10);
    NbtText(w, "");
    w.U8(8);
    NbtText(w, "id");
    NbtText(w, "Banner");
    w.U8(3);
    NbtText(w, "Base");
    w.U32(5);
    w.U8(9);
    NbtText(w, "Patterns");
    w.U8(10);
    w.U32(1);
    w.U8(8);
    NbtText(w, "Pattern");
    NbtText(w, "bs");
    w.U8(3);
    NbtText(w, "Color");
    w.U32(3);
    w.U8(0);
    w.U8(0);
    Reader n{w.bytes};
    json::Value tag;
    EXPECT_TRUE(ReadJavaNbt(n, tag)) << "NBT compound";
    EXPECT_FALSE(n.Remaining());
    EXPECT_EQ(tag.Find("id")->StringOrEmpty(), "Banner");
    EXPECT_EQ(tag.Find("Base")->NumberOr(), 5) << "nested list of compounds";
    EXPECT_EQ(tag.Find("Patterns")->ArrayOrEmpty().at(0).Find("Color")->NumberOr(), 3);
    BlockEntityStore store;
    store.Set(-2, 65, 3, tag);
    BlockEntity block;
    EXPECT_TRUE(store.Get(-2, 65, 3, block)) << "banner block entity application";
    EXPECT_EQ(block.base, 5);
    ASSERT_EQ(block.patterns.size(), 1);
    EXPECT_EQ(block.patterns[0].first, "bs");
    for (size_t size = 0; size < w.bytes.size(); size++) {
        Reader cut{std::span<const uint8_t>(w.bytes).first(size)};
        json::Value out;
        EXPECT_FALSE(ReadJavaNbt(cut, out)) << "reject truncated NBT";
    }
}

TEST(Java189Play, RejectsOversizedNbt) {
    json::Value tag;
    Writer invalid;
    invalid.U8(10);
    NbtText(invalid, "");
    invalid.U8(7);
    NbtText(invalid, "data");
    invalid.U32(0xffffffffu);
    Reader rbad{invalid.bytes};
    EXPECT_FALSE(ReadJavaNbt(rbad, tag)) << "oversized NBT array";
}

TEST(Java189Play, RejectsDeepNbt) {
    json::Value tag;
    Writer deep;
    deep.U8(10);
    NbtText(deep, "");
    for (int i = 0; i < 34; i++) {
        deep.U8(10);
        NbtText(deep, "a");
    }
    for (int i = 0; i < 35; i++)
        deep.U8(0);
    Reader d{deep.bytes};
    EXPECT_FALSE(ReadJavaNbt(d, tag)) << "deep compound limit";
}

TEST(Java189Play, PatchesMaps) {
    Writer mp;
    mp.Var(42);
    mp.U8(2);
    mp.Var(1);
    mp.U8(0x13);
    mp.U8(uint8_t(-6));
    mp.U8(12);
    mp.U8(2);
    mp.U8(2);
    mp.U8(126);
    mp.U8(126);
    const Bytes colors = {6, 7, 4, 0};
    mp.Array(colors);
    Reader mr{mp.bytes};
    MapPatch patch;
    EXPECT_TRUE(ReadMapPatch(mr, patch)) << "map icon layout";
    EXPECT_EQ(patch.id, 42);
    EXPECT_EQ(patch.scale, 2);
    EXPECT_EQ(patch.icons[0].type, 1);
    EXPECT_EQ(patch.icons[0].rotation, 3);
    EXPECT_EQ(patch.icons[0].x, -6);
    MapImage image;
    image.Apply(patch);
    EXPECT_EQ(image.pixels[126 * 128 + 126], 0xff7fb238u) << "map color update";
    EXPECT_EQ(image.pixels[126 * 128 + 127], MapArgb(7, 127, 126));
    EXPECT_EQ(image.pixels[127 * 128 + 127], MapArgb(0, 127, 127));
    EXPECT_EQ(image.pixels[0], 0) << "map partial patch preserves outside";
    EXPECT_EQ(image.revision, 1);
    Writer icons;
    icons.Var(42);
    icons.U8(4);
    icons.Var(0);
    icons.U8(0);
    Reader ir{icons.bytes};
    EXPECT_TRUE(ReadMapPatch(ir, patch)) << "icon-only update";
    image.Apply(patch);
    EXPECT_TRUE(image.icons.empty()) << "icon update preserves map";
    EXPECT_EQ(image.pixels[126 * 128 + 126], 0xff7fb238u);
    EXPECT_EQ(image.revision, 2);
    EXPECT_EQ(image.scale, 4);
    for (size_t size = 0; size < mp.bytes.size(); size++) {
        Reader cut{std::span<const uint8_t>(mp.bytes).first(size)};
        EXPECT_FALSE(ReadMapPatch(cut, patch)) << "reject truncated map";
    }
    auto badMap = mp;
    badMap.bytes[9] = 127;
    Reader badBounds{badMap.bytes};
    EXPECT_FALSE(ReadMapPatch(badBounds, patch)) << "reject rectangle outside map";
}

TEST(Java189Play, WorldBorder) {
    const auto now = WorldBorder::Clock::time_point{};
    WorldBorder border;
    Writer init;
    init.Var(3);
    init.F64(10);
    init.F64(-10);
    init.F64(20);
    init.F64(10);
    VLong(init, 2000);
    init.Var(29999984);
    init.Var(15);
    init.Var(5);
    Reader bi{init.bytes};
    EXPECT_TRUE(border.Read(bi, now)) << "border init";
    EXPECT_TRUE(border.active);
    EXPECT_EQ(border.Diameter(now), 20);
    EXPECT_EQ(border.warningTime, 15);
    EXPECT_EQ(border.Diameter(now + std::chrono::milliseconds(1000)), 15) << "border interpolation";
    EXPECT_EQ(border.Diameter(now + std::chrono::seconds(3)), 10);
    auto bounds = border.Bounds(now);
    EXPECT_EQ(bounds.minX, 0) << "border bounds";
    EXPECT_EQ(bounds.maxX, 20);
    EXPECT_EQ(bounds.minZ, -20);
    EXPECT_EQ(bounds.maxZ, 0);
    Air air;
    rig::Walker player;
    player.x = 19.5;
    player.y = 64;
    player.z = -5;
    const std::vector<physics::Box> nobody;
    const auto isOpen = [&](rig::Walker& body, int x) {
        const physics::java189::BorderedWorld world(air, bounds, body.x, body.z, body.side.outside, nobody);
        return world.CollisionQuery(x, 64, -5).Empty();
    };
    EXPECT_FALSE(isOpen(player, 20)) << "border collision only outside cells";
    EXPECT_TRUE(isOpen(player, 19));
    rig::move189(player, air, 1, 0, 0, false, false, false, bounds);
    EXPECT_LT(player.x, 20) << "movement stops at border";
    EXPECT_TRUE(player.horizontalCollision);
    rig::Walker remote;
    remote.x = 21.5;
    remote.y = 64;
    remote.z = -5;
    EXPECT_TRUE(isOpen(remote, 20)) << "outside player may reenter";
    EXPECT_TRUE(remote.side.outside);
    remote.x = 19.5;
    EXPECT_TRUE(isOpen(remote, 20)) << "outside player stays outside within one block of border";
    EXPECT_TRUE(remote.side.outside);
    remote.x = 18.5;
    EXPECT_FALSE(isOpen(remote, 20)) << "solid border resumes after reentry margin";
    EXPECT_FALSE(remote.side.outside);
    remote.x = 20.5;
    EXPECT_FALSE(isOpen(remote, 20)) << "inside player keeps border within one block outside";
    EXPECT_FALSE(remote.side.outside);
    Writer center;
    center.Var(2);
    center.F64(-20);
    center.F64(15);
    Reader cr{center.bytes};
    EXPECT_TRUE(border.Read(cr, now)) << "border centre";
    EXPECT_EQ(border.x, -20);
    EXPECT_EQ(border.z, 15);
    Writer size;
    size.Var(0);
    size.F64(8);
    Reader sz{size.bytes};
    EXPECT_TRUE(border.Read(sz, now)) << "border instant resize";
    EXPECT_EQ(border.Diameter(now), 8);
    EXPECT_EQ(border.duration, 0);
    Writer bad;
    bad.Var(1);
    bad.F64(8);
    bad.F64(16);
    for (int i = 0; i < 11; i++)
        bad.U8(255);
    Reader br{bad.bytes};
    EXPECT_FALSE(border.Read(br, now)) << "invalid duration leaves border intact";
    EXPECT_EQ(border.Diameter(now), 8);
}

TEST(Java189Play, Statistics) {
    Writer stats;
    stats.Var(2);
    stats.String("stat.jump");
    stats.Var(7);
    stats.String("stat.walkOneCm");
    stats.Var(100);
    Reader sr{stats.bytes};
    std::map<std::string, int32_t> values;
    EXPECT_TRUE(ReadStatistics(sr, values));
    EXPECT_EQ(values["stat.jump"], 7);
    ASSERT_EQ(values.size(), 2);
    Writer update;
    update.Var(1);
    update.String("stat.jump");
    update.Var(9);
    Reader ur{update.bytes};
    EXPECT_TRUE(ReadStatistics(ur, values)) << "statistics delta";
    EXPECT_EQ(values["stat.jump"], 9);
    EXPECT_EQ(values["stat.walkOneCm"], 100);
    update.bytes.pop_back();
    Reader trunc{update.bytes};
    EXPECT_FALSE(ReadStatistics(trunc, values)) << "atomic statistics rejection";
    EXPECT_EQ(values["stat.jump"], 9);
}

TEST(Java189Play, Completions) {
    Writer completion;
    completion.Var(2);
    completion.String("/help");
    completion.String("/hello");
    Reader comp{completion.bytes};
    std::vector<std::string> suggestions;
    EXPECT_TRUE(ReadStringList(comp, suggestions)) << "tab completion results";
    ASSERT_EQ(suggestions.size(), 2);
    EXPECT_EQ(suggestions[1], "/hello");
}

TEST(Java189Play, PluginChannels) {
    PluginState plugins;
    Writer brand;
    brand.String("vanilla");
    Reader bd{brand.bytes};
    EXPECT_TRUE(plugins.Read("MC|Brand", bd)) << "server brand";
    EXPECT_EQ(plugins.brand, "vanilla");
    const Bytes ch = {'a', 0, 'b'};
    Reader reg{ch};
    EXPECT_TRUE(plugins.Read("REGISTER", reg)) << "channel register";
    EXPECT_EQ(plugins.channels.size(), 2);
    const Bytes a = {'a'};
    Reader unreg{a};
    EXPECT_TRUE(plugins.Read("UNREGISTER", unreg)) << "channel unregister";
    EXPECT_FALSE(plugins.channels.contains("a"));
    EXPECT_TRUE(plugins.channels.contains("b"));
}

TEST(Java189Play, CombatEvents) {
    Writer combat;
    combat.Var(2);
    combat.Var(42);
    combat.U32(17);
    combat.String("{\"text\":\"died\"}");
    Reader co{combat.bytes};
    CombatEvent event;
    EXPECT_TRUE(event.Read(co)) << "combat death";
    EXPECT_EQ(event.action, 2);
    EXPECT_EQ(event.player, 42);
    EXPECT_EQ(event.opponent, 17);
    combat.bytes.pop_back();
    Reader cc{combat.bytes};
    EXPECT_FALSE(event.Read(cc)) << "invalid combat event atomic";
    EXPECT_EQ(event.player, 42);
    Writer end;
    end.Var(1);
    end.Var(70);
    end.U32(0xffffffffu);
    Reader ce{end.bytes};
    EXPECT_TRUE(event.Read(ce)) << "combat duration";
    EXPECT_EQ(event.duration, 70);
    EXPECT_EQ(event.opponent, -1);
}
