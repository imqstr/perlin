#include "network/java/JavaProtocol.hpp"
#include "network/java/JavaChunks.hpp"
#include "network/java/JavaSlot.hpp"
#include "network/java/JavaTarget.hpp"
#include <gtest/gtest.h>
#include <random>
using namespace perlin::java;

TEST(JavaProtocol189, VariableIntegersAndPositions) {
    for (uint32_t n : {0u, 1u, 127u, 128u, 255u, 16383u, 16384u, 0x7fffffffu, 0xffffffffu}) {
        Writer w;
        w.Var(n);
        Reader r{w.bytes};
        EXPECT_EQ(r.Var(), n);
        EXPECT_TRUE(r.ok);
        EXPECT_EQ(r.Remaining(), 0);
    }
    Writer w;
    w.Position(-12345, 255, 23456);
    Reader p{w.bytes};
    int x, y, z;
    p.Position(x, y, z);
    EXPECT_EQ(x, -12345);
    EXPECT_EQ(y, 255);
    EXPECT_EQ(z, 23456);
}

TEST(JavaProtocol189, FramesSurviveRandomCutsAndCompression) {
    std::mt19937 rng(47);
    for (int i = 0; i < 500; i++) {
        Bytes b(rng() % 4096);
        for (auto& v : b)
            v = static_cast<uint8_t>(rng());
        int threshold = i % 3 == 0 ? -1 : i % 3 == 1 ? 256 : 0;
        Bytes wire = Frame(i % 128, b, threshold), incoming, decoded;
        size_t offset = 0;
        EXPECT_FALSE(wire.empty());
        for (size_t j = 0; j < wire.size();) {
            auto n = std::min<size_t>(wire.size() - j, 1 + rng() % 64);
            incoming.insert(incoming.end(), wire.begin() + j, wire.begin() + j + n);
            j += n;
            auto result = Extract(incoming, offset, decoded, threshold);
            EXPECT_EQ(result, (j == wire.size() ? Decode::Packet : Decode::NeedMore));
        }
        Reader r{decoded};
        EXPECT_EQ(r.Var(), uint32_t(i % 128));
        auto data = r.Raw(r.Remaining());
        EXPECT_TRUE(std::ranges::equal(data, b));
    }
}

TEST(JavaProtocol189, RejectsBrokenFrames) {
    Bytes invalid{0x80, 0x80, 0x80};
    size_t offset = 0;
    Bytes out;
    EXPECT_EQ(Extract(invalid, offset, out, -1), Decode::Invalid);
    Bytes truncated{1, 0};
    Reader tr{truncated};
    tr.Raw(3);
    EXPECT_FALSE(tr.ok);
    EXPECT_EQ(SignedSha1("Notch", {}, {}), "4ed1f46bbe04bc756bcb17c0c7ce3e4632f06a48");
    EXPECT_EQ(SignedSha1("jeb_", {}, {}), "-7c9d5b0044c130109a5d7b5fb5c317c02b4e28c1");
    EXPECT_EQ(SignedSha1("simon", {}, {}), "88e16a1019277b15d58faf0541e11910eb756f6");
}

TEST(JavaProtocol189, ParsesTargets) {
    std::string host;
    uint16_t port = 0;
    EXPECT_TRUE(ParseTarget("java://localhost", host, port));
    EXPECT_EQ(host, "localhost");
    EXPECT_EQ(port, 25565);
    EXPECT_TRUE(ParseTarget("java://[::1]:25566", host, port));
    EXPECT_EQ(host, "::1");
    EXPECT_EQ(port, 25566);
    EXPECT_FALSE(ParseTarget("java://host:0", host, port));
    EXPECT_FALSE(ParseTarget("java://host:25565abc", host, port));
    EXPECT_FALSE(ParseTarget("java://host/path", host, port));
    EXPECT_EQ(Target("example.com", true), "java://example.com");
}

TEST(JavaProtocol189, DecodesColumns) {
    for (bool sky : {false, true}) {
        uint16_t mask = 5;
        Bytes col(ColumnBytes(mask, sky, true));
        col[0] = 0x12;
        col[8192] = 0x32;
        col.back() = 42;
        Reader r{col};
        int sections = 0;
        bool biome = false;
        EXPECT_TRUE(DecodeColumn(
            r, mask, sky, true,
            [&](int y, const auto& cells) {
                sections++;
                EXPECT_EQ(cells[0], (y == 0 ? 0x12 : y == 2 ? 0x32 : 0));
            },
            [&](auto b) {
                biome = b.size() == 256 && b.back() == 42;
            }));
        EXPECT_EQ(sections, 16);
        EXPECT_TRUE(biome);
        EXPECT_EQ(r.Remaining(), 0);
        col.pop_back();
        Reader bad{col};
        EXPECT_FALSE(DecodeColumn(bad, mask, sky, true, [](auto, auto) {}, [](auto) {}));
    }
}

TEST(JavaProtocol189, LegacyBlockNames) {
    EXPECT_EQ(LegacyBlock(35 * 16 + 14), "minecraft:red_wool");
    EXPECT_EQ(LegacyBlock(197 * 16), "minecraft:dark_oak_door");
    EXPECT_EQ(ItemName(276, 0), "minecraft:diamond_sword");
    EXPECT_EQ(ItemName(322, 1), "minecraft:enchanted_golden_apple");
}

TEST(JavaProtocol189, ReadsItemSlots) {
    Writer item;
    item.U16(276);
    item.U8(1);
    item.U16(7);
    item.U8(10);
    item.U16(0);
    item.U8(3);
    item.U16(1);
    item.U8('x');
    item.U32(42);
    item.U8(0);
    Reader sr{item.bytes};
    Slot slot;
    EXPECT_TRUE(ReadSlot(sr, slot));
    EXPECT_EQ(slot.id, 276);
    EXPECT_EQ(slot.count, 1);
    EXPECT_EQ(slot.damage, 7);
    EXPECT_EQ(slot.encoded, item.bytes);
    EXPECT_EQ(sr.Remaining(), 0);
    item.bytes.pop_back();
    Reader bad{item.bytes};
    EXPECT_FALSE(ReadSlot(bad, slot));
}
