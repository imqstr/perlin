#include "network/java/JavaTeams.hpp"
#include "network/java/JavaProtocol.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
using namespace perlin::java;

namespace {
    Writer Team(uint8_t color, uint8_t mode = 0, std::string_view name = "team") {
        Writer w;
        w.String(name);
        w.U8(mode);
        if (mode == 0 || mode == 2) {
            w.String("Display");
            w.String("[Prefix] ");
            w.String(" Suffix");
            w.U8(3);
            w.String("always");
            w.U8(color);
        }
        if (mode == 0 || mode == 3 || mode == 4) {
            w.Var(2);
            w.String("Player");
            w.String("\xf0\x9f\x8d\xab");
        }
        return w;
    }
}
TEST(Java189Teams, AcceptsEveryColor) {
    TeamBook book;
    TeamUpdate t;
    std::string_view error;
    for (int color = 0; color < 256; ++color) {
        auto w = Team(static_cast<uint8_t>(color));
        Reader r{w.bytes};
        EXPECT_TRUE(ConsumeTeamPacket(r, t, error));
        EXPECT_TRUE(r.ok);
        EXPECT_FALSE(r.Remaining());
        EXPECT_TRUE(error.empty());
        EXPECT_EQ(t.color, (color < 16 ? color : -1));
        EXPECT_EQ(t.members.size(), 2);
        book.Apply(t);
        EXPECT_EQ(book.Format("\xf0\x9f\x8d\xab"), "[Prefix] \xf0\x9f\x8d\xab Suffix");
    }
}

TEST(Java189Teams, AcceptsEveryMode) {
    TeamBook book;
    TeamUpdate t;
    std::string_view error;
    for (uint8_t mode = 1; mode <= 4; ++mode) {
        auto w = Team(21, mode);
        Reader r{w.bytes};
        EXPECT_TRUE(ConsumeTeamPacket(r, t, error));
        EXPECT_EQ(t.mode, mode);
        book.Apply(t);
    }
}

TEST(Java189Teams, KeepsMembersAfterBrokenPackets) {
    TeamBook book;
    TeamUpdate t;
    std::string_view error;
    auto empty = Team(255, 0, "");
    Reader er{empty.bytes};
    EXPECT_TRUE(ConsumeTeamPacket(er, t, error));
    auto good = Team(21);
    Reader goodr{good.bytes};
    EXPECT_TRUE(ConsumeTeamPacket(goodr, t, error));
    book.Apply(t);
    for (size_t n = 0; n < good.bytes.size(); n++) {
        Reader cut{std::span<const uint8_t>(good.bytes).first(n)};
        TeamUpdate unchanged = t;
        EXPECT_FALSE(ConsumeTeamPacket(cut, unchanged, error));
        EXPECT_TRUE(cut.ok);
        EXPECT_FALSE(cut.Remaining());
        EXPECT_FALSE(error.empty());
        EXPECT_EQ(unchanged.id, t.id);
        EXPECT_EQ(unchanged.members, t.members);
        EXPECT_EQ(unchanged.prefix, t.prefix);
    }
    auto extra = good;
    extra.U8(0xff);
    Reader trailing{extra.bytes};
    EXPECT_FALSE(ConsumeTeamPacket(trailing, t, error));
    EXPECT_TRUE(trailing.ok);
    EXPECT_FALSE(trailing.Remaining());
    EXPECT_EQ(error, "team trailing data");
}

TEST(Java189Teams, RejectsUnknownModesAndHugeLists) {
    TeamUpdate t;
    std::string_view error;
    Writer unknown;
    unknown.String("team");
    unknown.U8(6);
    Reader badMode{unknown.bytes};
    EXPECT_FALSE(ConsumeTeamPacket(badMode, t, error));
    EXPECT_TRUE(badMode.ok);
    EXPECT_FALSE(badMode.Remaining());
    EXPECT_EQ(error, "team action");
    Writer excessive;
    excessive.String("team");
    excessive.U8(3);
    excessive.Var(16385);
    Reader badCount{excessive.bytes};
    EXPECT_FALSE(ConsumeTeamPacket(badCount, t, error));
    EXPECT_TRUE(badCount.ok);
    EXPECT_FALSE(badCount.Remaining());
    EXPECT_EQ(error, "team member count");
}

TEST(Java189Teams, BrokenPacketDoesNotEndTheConnection) {
    TeamBook book;
    TeamUpdate t;
    std::string_view error;
    auto good = Team(21);
    Writer unknown;
    unknown.String("team");
    unknown.U8(6);
    // A rejected scoreboard packet must not alter the next frame's reader or the team book.
    Writer keepalive;
    keepalive.Var(123456);
    for (int compression : {-1, 1, 256}) {
        Bytes stream = Frame(62, good.bytes, compression);
        auto bad = Frame(62, unknown.bytes, compression);
        auto next = Frame(0, keepalive.bytes, compression);
        stream.insert(stream.end(), bad.begin(), bad.end());
        stream.insert(stream.end(), next.begin(), next.end());
        size_t offset = 0;
        Bytes body;
        EXPECT_EQ(Extract(stream, offset, body, compression), Decode::Packet);
        Reader a{body};
        EXPECT_EQ(a.Var(), 62);
        EXPECT_TRUE(ConsumeTeamPacket(a, t, error));
        book.Apply(t);
        EXPECT_EQ(Extract(stream, offset, body, compression), Decode::Packet);
        Reader b{body};
        EXPECT_EQ(b.Var(), 62);
        EXPECT_FALSE(ConsumeTeamPacket(b, t, error));
        EXPECT_TRUE(b.ok);
        EXPECT_FALSE(b.Remaining());
        EXPECT_EQ(Extract(stream, offset, body, compression), Decode::Packet);
        Reader c{body};
        EXPECT_EQ(c.Var(), 0);
        EXPECT_EQ(c.Var(), 123456);
        EXPECT_TRUE(c.ok);
        EXPECT_FALSE(c.Remaining());
        EXPECT_EQ(book.Format("Player"), "[Prefix] Player Suffix");
    }
}
