#include "network/java/1.12.2/Java1122Wire.hpp"
#include "network/java/1.12.2/Java1122Chunks.hpp"
#include "network/java/JavaWire.hpp"
#include <gtest/gtest.h>
#include <cstdlib>

using namespace perlin::java;
namespace {
    namespace v = perlin::java::v1122;

    Writer ColumnFixture(unsigned bits, bool sky, bool full) {
        Writer data;
        data.U8(bits);
        const bool local = bits <= 8;
        const unsigned count = local ? 1u << bits : 0;
        data.Var(count);
        for (unsigned i = 0; i < count; ++i)
            data.Var(i * 3);
        std::vector<uint64_t> words(bits * 64, 0);
        for (unsigned i = 0; i < 4096; ++i) {
            uint64_t value = (i * 73 + 7) & ((1u << bits) - 1);
            const unsigned start = i * bits, shift = start % 64;
            words[start / 64] |= value << shift;
            if (shift + bits > 64)
                words[start / 64 + 1] |= value >> (64 - shift);
        }
        data.Var(words.size());
        for (auto word : words)
            data.U64(word);
        for (unsigned i = 0; i < 2048; ++i)
            data.U8(0x31);
        if (sky)
            for (unsigned i = 0; i < 2048; ++i)
                data.U8(0xfa);
        if (full)
            for (unsigned i = 0; i < 256; ++i)
                data.U8(i);
        Writer packet;
        packet.U32(-123);
        packet.U32(456);
        packet.U8(full);
        packet.Var(1 << 5);
        packet.Array(data.bytes);
        packet.Var(1);
        packet.U8(10); // empty compound NBT
        packet.U16(0);
        packet.U8(0);
        return packet;
    }
}
TEST(JavaWire1122, VersionAndPacketCounts) {
    EXPECT_TRUE(kVersion189.stable) << "1.12.2 remains experimental";
    EXPECT_FALSE(kVersion1122.stable);
    EXPECT_TRUE(RegisteredPlay(Version::Release1122, 79, true)) << "80 clientbound registrations";
    EXPECT_FALSE(RegisteredPlay(Version::Release1122, 80, true));
    EXPECT_TRUE(RegisteredPlay(Version::Release1122, 32, false)) << "33 serverbound registrations";
    EXPECT_FALSE(RegisteredPlay(Version::Release1122, 33, false));
}

TEST(JavaWire1122, Handshake) {
    Writer handshake;
    handshake.Var(340);
    handshake.String("localhost");
    handshake.U16(25565);
    handshake.Var(2);
    EXPECT_TRUE(ValidateHandshake(0, handshake.bytes, Version::Release1122)) << "protocol 340 handshake";
    EXPECT_FALSE(ValidateHandshake(0, handshake.bytes)) << "1.8.9 must reject protocol 340";
}

TEST(JavaWire1122, JoinGame) {
    Writer join;
    join.U32(123);
    join.U8(1);
    join.U32(-1);
    join.U8(2);
    join.U8(20);
    join.String("default");
    join.U8(0);
    Reader j{join.bytes};
    v::JoinGame game;
    EXPECT_TRUE(v::ReadJoinGame(j, game)) << "join dimension is signed int32";
    EXPECT_EQ(game.dimension, -1);
    EXPECT_EQ(game.mode, 1);
    EXPECT_EQ(game.entity, 123);
}

TEST(JavaWire1122, Teleports) {
    Writer t;
    t.F64(1.0);
    t.F64(42.0);
    t.F64(-2.0);
    t.F32(10);
    t.F32(30);
    t.U8(1 | 4 | 8);
    t.Var(300);
    Reader tr{t.bytes};
    v::Teleport teleport;
    PositionLook previous{{10, 64, 20}, 90, 0};
    EXPECT_TRUE(v::ReadTeleport(tr, previous, teleport)) << "relative position/look and teleport id";
    EXPECT_EQ(teleport.id, 300);
    EXPECT_EQ(teleport.pose.position, (std::array<double, 3>{11, 42, 18}));
    EXPECT_EQ(teleport.pose.yaw, 100);
    std::array<double, 3> velocity{1, 2, 3};
    v::ApplyTeleportVelocity(teleport, velocity);
    EXPECT_EQ(velocity, (std::array<double, 3>{1, 0, 3})) << "only absolute axes reset velocity";
    auto replies = v::TeleportReplies(teleport);
    EXPECT_EQ(replies[0].id, v::Serverbound::TeleportConfirm) << "teleport confirmation body";
    EXPECT_EQ(replies[0].body.bytes, Bytes({0xac, 2}));
    EXPECT_EQ(replies[1].id, v::Serverbound::PositionLook) << "teleport position reply";
    ASSERT_EQ(replies[1].body.bytes.size(), 33);
    EXPECT_EQ(replies[1].body.bytes.back(), 0);
    for (auto& reply : replies)
        EXPECT_TRUE(v::ValidateServerbound(static_cast<uint32_t>(reply.id), reply.body.bytes))
            << "valid teleport reply";
    for (size_t n = 0; n < t.bytes.size(); ++n) {
        Reader shortPacket{std::span(t.bytes).first(n)};
        EXPECT_FALSE(v::ReadTeleport(shortPacket, previous, teleport)) << "truncated teleport rejected";
    }
}

TEST(JavaWire1122, MovementIsSentWhenItChanges) {
    PositionLook previous{{10, 64, 20}, 90, 0};
    v::MovementEncoder encoder;
    encoder.Reset(previous, true);
    for (unsigned i = 0; i < 19; ++i)
        EXPECT_FALSE(encoder.Encode(previous, true)) << "stationary ground unchanged does not transmit";
    EXPECT_EQ(encoder.Encode(previous, true)->id, v::Serverbound::Position)
        << "position refresh exactly tick 20";
    EXPECT_EQ(encoder.Encode(previous, false)->id, v::Serverbound::Ground)
        << "ground change sends ground-only";
    previous.yaw += 1;
    EXPECT_EQ(encoder.Encode(previous, false)->id, v::Serverbound::Look) << "rotation-only packet";
    previous.position[0] += .1;
    previous.pitch += 1;
    EXPECT_EQ(encoder.Encode(previous, true)->id, v::Serverbound::PositionLook) << "move and look packet";
}

TEST(JavaWire1122, KeepAliveKeepsAllBits) {
    Writer keep;
    keep.U64(0xabcdef0123456789ull);
    Reader kr{keep.bytes};
    auto k = v::KeepAliveReply(kr);
    ASSERT_TRUE(k) << "64-bit keepalive echoes all bits";
    EXPECT_EQ(k->id, v::Serverbound::KeepAlive);
    EXPECT_EQ(k->body.bytes, keep.bytes);
}

TEST(JavaWire1122, Velocity) {
    Writer vel;
    vel.Var(3);
    vel.U16(-8000);
    vel.U16(4000);
    vel.U16(0);
    Reader vr{vel.bytes};
    v::VelocityUpdate update;
    EXPECT_TRUE(v::ReadVelocity(vr, update)) << "signed velocity units";
    EXPECT_EQ(update.velocity, (std::array<double, 3>{-1, .5, 0}));
}

TEST(JavaWire1122, ServerboundPackets) {
    auto place = v::BlockPlace(-7, 63, 12, 1, v::Hand::Off, .25f, .5f, .75f);
    EXPECT_TRUE(v::ValidateServerbound(static_cast<uint32_t>(place.id), place.body.bytes))
        << "offhand block placement with float cursors";
    EXPECT_TRUE(v::ValidateServerbound(0x20, v::HandPacket(v::Serverbound::UseItem, v::Hand::Off).body.bytes))
        << "offhand use item";
    EXPECT_FALSE(v::ValidateServerbound(0x20, Bytes{2})) << "invalid hand rejected";
    const auto paddles = v::BoatPaddles(true, false);
    EXPECT_EQ(paddles.body.bytes, Bytes({1, 0})) << "boat paddle packet";
    EXPECT_TRUE(v::ValidateServerbound(0x11, paddles.body.bytes));
    const auto craft = v::RequestRecipe(3, 300, true);
    EXPECT_EQ(craft.body.bytes, Bytes({3, 0xac, 2, 1})) << "craft recipe packet";
    EXPECT_TRUE(v::ValidateServerbound(0x12, craft.body.bytes));
    const auto shown = v::RecipeShown(300);
    EXPECT_EQ(shown.body.bytes, Bytes({0, 0, 0, 1, 44})) << "recipe shown uses fixed int";
    EXPECT_TRUE(v::ValidateServerbound(0x17, shown.body.bytes));
    EXPECT_TRUE(v::ValidateServerbound(0x17, v::RecipeSettings(true, false).body.bytes));
    EXPECT_TRUE(
        v::ValidateServerbound(0x19, v::SelectAdvancement(std::string("minecraft:story/root")).body.bytes))
        << "select advancement tab";
    EXPECT_EQ(v::SelectAdvancement(std::nullopt).body.bytes, Bytes({1})) << "close advancement tab";
    EXPECT_TRUE(v::ValidateServerbound(0x19, Bytes{1}));
    EXPECT_FALSE(v::ValidateServerbound(0x11, Bytes{2, 0})) << "invalid native actions rejected";
    EXPECT_FALSE(v::ValidateServerbound(0x17, Bytes{1, 1, 2}));
    EXPECT_FALSE(v::ValidateServerbound(0x19, Bytes{2}));
}

TEST(JavaWire1122, DetectsForge) {
    Writer plugin;
    plugin.String("FML|HS");
    plugin.U8(0);
    Reader pr{plugin.bytes};
    std::string channel;
    Bytes payload;
    EXPECT_TRUE(v::ReadPluginMessage(pr, channel, payload)) << "Forge handshake channel detection";
    EXPECT_TRUE(v::ForgeChannel(channel));
    EXPECT_FALSE(v::ValidateServerbound(0x09, plugin.bytes)) << "no fake Forge handshake";
}

TEST(JavaWire1122, DecodesColumns) {
    for (unsigned bits : {4, 5, 6, 7, 8, 13, 14, 15, 16}) {
        for (bool sky : {false, true}) {
            const unsigned global = std::max(bits, 13u);
            const auto packet = ColumnFixture(bits, sky, true);
            Reader in{packet.bytes};
            const auto decoded = v::ReadColumn(in, sky, global);
            ASSERT_TRUE(decoded) << "chunk header and section order";
            EXPECT_EQ(decoded->x, -123);
            EXPECT_EQ(decoded->z, 456);
            EXPECT_EQ(decoded->mask, 32);
            ASSERT_EQ(decoded->sections.size(), 1);
            EXPECT_EQ(decoded->sections[0].y, 5);
            EXPECT_EQ(decoded->biomes[255], 255);
            EXPECT_EQ(decoded->blockEntities.size(), 1);
            for (unsigned i = 0; i < 4096; ++i) {
                const unsigned value = (i * 73 + 7) & ((1u << bits) - 1);
                EXPECT_EQ(decoded->sections[0].states[i], value * (bits <= 8 ? 3u : 1u))
                    << "packed index across long boundaries";
                EXPECT_EQ(decoded->sections[0].lighting[i], (i % 2 ? (sky ? 0xf3 : 3) : (sky ? 0xa1 : 1)))
                    << "light nibble order";
            }
            Reader shortPacket{std::span(packet.bytes).first(packet.bytes.size() - 1)};
            EXPECT_FALSE(v::ReadColumn(shortPacket, sky, global)) << "truncated NBT rejected";
            if (bits > 13) {
                Reader vanilla{packet.bytes};
                EXPECT_FALSE(v::ReadColumn(vanilla, sky)) << "unnegotiated Forge registry rejected";
            }
        }
    }
}
