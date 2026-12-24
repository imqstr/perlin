#include "client/systems/replay/PacketRecording.hpp"
#include "client/systems/replay/JavaSessionCache.hpp"
#include "network/java/JavaChunks.hpp"

#include "../support/ReplaySnapshot.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <numeric>

using namespace perlin;
using java::Version;
using java::Writer;
using replay::Dir;

namespace {
    // Native packet numbers of the packets the tests send.
    struct Ids {
        uint32_t join, respawn, column, block, explosion, destroy, move, metadata, player, list, listRemove,
            objective, score, team, time, health, keepAlive, position, slot, items;
    };
    constexpr Ids k189{0x01, 0x07, 0x21, 0x23, 0x27, 0x13, 0x15, 0x1c, 0x0c, 0x38,
                       0x38, 0x3b, 0x3c, 0x3e, 0x03, 0x06, 0x00, 0x08, 0x2f, 0x30};
    constexpr Ids k1122{0x23, 0x35, 0x20, 0x0b, 0x1c, 0x32, 0x26, 0x3c, 0x05, 0x2e,
                        0x2e, 0x42, 0x45, 0x44, 0x47, 0x41, 0x1f, 0x2f, 0x16, 0x14};
    constexpr Ids k1201{0x28, 0x41, 0x24, 0x0a, 0x1d, 0x3e, 0x2b, 0x52, 0x03, 0x3a,
                        0x39, 0x58, 0x5b, 0x5a, 0x5e, 0x57, 0x23, 0x3c, 0x14, 0x12};

    struct Rig {
        Version version;
        Ids ids;
        replay::JavaSessionCache cache{version};

        explicit Rig(Version v)
            : version(v), ids(v == Version::Release189    ? k189
                              : v == Version::Release1122 ? k1122
                                                          : k1201) {
            Join(0);
        }
        bool Modern() const {
            return version == Version::Release1201;
        }
        void Send(uint32_t id, const Writer& body) {
            EXPECT_TRUE(cache.Keeps(Dir::ToClient, id));
            cache.OnPacket(Dir::ToClient, id, body.bytes);
        }
        static std::string World(int dimension) {
            return dimension == 0 ? "minecraft:overworld" : "minecraft:the_nether";
        }
        void Join(int dimension) {
            Writer p;
            p.U32(1);
            if (Modern()) {
                p.U8(0);
                p.U8(0);
                p.U8(255);
                p.Var(1);
                p.String("minecraft:overworld");
                p.U8(10); // an empty registry
                p.U16(0);
                p.U8(0);
                p.String(World(dimension));
                p.String(World(dimension));
            } else {
                p.U8(0);
                if (version == Version::Release1122)
                    p.U32(static_cast<uint32_t>(dimension));
                else
                    p.U8(static_cast<uint8_t>(dimension));
                p.U8(1);
                p.U8(20);
                p.String("default");
                p.U8(0);
            }
            Send(ids.join, p);
        }
        void Respawn(int dimension) {
            Writer p;
            if (Modern()) {
                p.String(World(dimension));
                p.String(World(dimension));
            } else {
                p.U32(static_cast<uint32_t>(dimension));
                p.U8(1);
                p.U8(0);
                p.String("default");
            }
            Send(ids.respawn, p);
        }
        void Column(int x, int z) {
            Writer p;
            p.U32(static_cast<uint32_t>(x));
            p.U32(static_cast<uint32_t>(z));
            if (version == Version::Release189) {
                p.U8(1);
                p.U16(1);
            } else if (version == Version::Release1122) {
                p.U8(1);
                p.Var(1);
            }
            p.U32(0xabcdef);
            Send(ids.column, p);
        }
        void Position(Writer& p, int x, int y, int z) const {
            if (Modern())
                p.U64((static_cast<uint64_t>(x) & 0x3ffffff) << 38 |
                      (static_cast<uint64_t>(z) & 0x3ffffff) << 12 | (static_cast<uint64_t>(y) & 0xfff));
            else
                p.Position(x, y, z);
        }
        void Block(int x, int y, int z, uint32_t state) {
            Writer p;
            Position(p, x, y, z);
            p.Var(state);
            Send(ids.block, p);
        }
        void SpawnPlayer(uint32_t id, uint8_t uuid, double x, double y, double z) {
            Writer p;
            p.Var(id);
            Uuid(p, uuid);
            for (const double value : {x, y, z}) {
                if (version == Version::Release189)
                    p.U32(static_cast<uint32_t>(static_cast<int32_t>(value * 32)));
                else
                    p.F64(value);
            }
            p.U8(10);
            p.U8(20);
            if (version == Version::Release189)
                p.U16(0);
            if (!Modern())
                p.U8(version == Version::Release189 ? 127 : 255);
            Send(ids.player, p);
        }
        void Move(uint32_t id, double x) {
            Writer p;
            p.Var(id);
            if (version == Version::Release189) {
                p.U8(static_cast<uint8_t>(static_cast<int8_t>(x * 32)));
                p.U8(0);
                p.U8(0);
            } else {
                p.U16(static_cast<uint16_t>(static_cast<int16_t>(x * 4096)));
                p.U16(0);
                p.U16(0);
            }
            p.U8(1);
            Send(ids.move, p);
        }
        // Each field is a byte with its index as the value.
        void Metadata(uint32_t id, std::initializer_list<uint8_t> fields) {
            Writer p;
            p.Var(id);
            for (const uint8_t field : fields) {
                p.U8(field);
                if (version != Version::Release189)
                    p.Var(0);
                p.U8(field);
            }
            p.U8(version == Version::Release189 ? 127 : 255);
            Send(ids.metadata, p);
        }
        void Destroy(uint32_t id) {
            Writer p;
            p.Var(1);
            p.Var(id);
            Send(ids.destroy, p);
        }
        static void Uuid(Writer& p, uint8_t uuid) {
            for (int i = 0; i < 16; ++i)
                p.U8(uuid);
        }
        void List(uint8_t uuid, const char* name) {
            Writer p;
            if (Modern()) {
                p.U8(1 | 8);
                p.Var(1);
                Uuid(p, uuid);
                p.String(name);
                p.Var(0);
                p.U8(1);
            } else {
                p.Var(0);
                p.Var(1);
                Uuid(p, uuid);
                p.String(name);
                p.Var(0);
                p.Var(0);
                p.Var(20);
                p.U8(0);
            }
            Send(ids.list, p);
        }
        void Unlist(uint8_t uuid) {
            Writer p;
            if (!Modern())
                p.Var(4);
            p.Var(1);
            Uuid(p, uuid);
            Send(ids.listRemove, p);
        }
        int Count(uint32_t id) const {
            const auto records = test::snapshotRecords(cache);
            return static_cast<int>(std::ranges::count(records, id, &replay::Record::id));
        }
        size_t At(uint32_t id) const {
            const auto records = test::snapshotRecords(cache);
            return static_cast<size_t>(std::ranges::find(records, id, &replay::Record::id) - records.begin());
        }
        replay::Record Find(uint32_t id) const {
            const auto records = test::snapshotRecords(cache);
            const auto found = std::ranges::find(records, id, &replay::Record::id);
            EXPECT_NE(found, records.end());
            return *found;
        }
    };
}

class JavaSessionCacheVersions : public testing::TestWithParam<Version> {};

INSTANTIATE_TEST_SUITE_P(Java, JavaSessionCacheVersions,
                         testing::Values(Version::Release189, Version::Release1122, Version::Release1201),
                         [](const testing::TestParamInfo<Version>& info) {
                             return info.param == Version::Release189    ? "Release189"
                                    : info.param == Version::Release1122 ? "Release1122"
                                                                         : "Release1201";
                         });

TEST_P(JavaSessionCacheVersions, WorldFollowsTheLastPackets) {
    const Version version = GetParam();
    Rig rig(version);
    EXPECT_EQ(test::snapshotRecords(rig.cache).front().id, rig.ids.join);
    EXPECT_FALSE(rig.cache.Keeps(Dir::ToClient, rig.ids.keepAlive));
    rig.Block(1, 64, 1, 5);
    EXPECT_EQ(rig.Count(rig.ids.block), 0); // no column to change yet
    rig.Column(0, 0);
    rig.Column(-1, 0);
    rig.Block(1, 64, 1, 5);
    rig.Block(1, 64, 1, 6);
    rig.Block(2, 64, 1, 7);
    rig.Block(-3, 64, 1, 8);
    EXPECT_EQ(rig.Count(rig.ids.column), 2);
    EXPECT_EQ(rig.Count(rig.ids.block), 3);
    EXPECT_LT(rig.At(rig.ids.column), rig.At(rig.ids.block));

    Writer boom;
    for (int i = 0; i < 3; ++i) {
        const double centre = i == 1 ? 64 : 1;
        rig.Modern() ? boom.F64(centre) : boom.F32(static_cast<float>(centre));
    }
    boom.F32(4);
    rig.Modern() ? boom.Var(1) : boom.U32(1);
    boom.U8(1); // clears 2, 64, 1
    boom.U8(0);
    boom.U8(0);
    for (int i = 0; i < 3; ++i)
        boom.F32(0);
    rig.Send(rig.ids.explosion, boom);
    EXPECT_EQ(rig.Count(rig.ids.block), 3);
    EXPECT_EQ(rig.Count(rig.ids.explosion), 0);

    // A new column replaces the changes made to the old one.
    rig.Column(0, 0);
    EXPECT_EQ(rig.Count(rig.ids.column), 2);
    EXPECT_EQ(rig.Count(rig.ids.block), 1);

    rig.Respawn(0);
    EXPECT_EQ(rig.Count(rig.ids.column), 2);
    EXPECT_EQ(rig.At(rig.ids.respawn), 1);
    rig.Respawn(-1);
    EXPECT_EQ(rig.Count(rig.ids.column), 0);
    EXPECT_EQ(rig.Count(rig.ids.respawn), 1);

    EXPECT_TRUE(replay::IsJavaWorldPacket(version, rig.ids.column));
    EXPECT_TRUE(replay::IsJavaWorldPacket(version, rig.ids.block));
    EXPECT_FALSE(replay::IsJavaWorldPacket(version, rig.ids.join));
    EXPECT_FALSE(replay::IsJavaWorldPacket(version, rig.ids.player));
}

TEST_P(JavaSessionCacheVersions, ActorsAreFoldedIntoTheirSpawn) {
    const Version version = GetParam();
    Rig rig(version);
    rig.List(9, "Alex");
    rig.SpawnPlayer(7, 9, 4, 65, -4);
    for (int i = 0; i < 40; ++i)
        rig.Move(7, 0.5);
    const auto spawn = rig.Find(rig.ids.player);
    java::Reader in{spawn.body};
    EXPECT_EQ(in.Var(), 7);
    in.Raw(16);
    const auto coordinate = [&] {
        return version == Version::Release189 ? static_cast<int32_t>(in.U32()) / 32.0 : in.F64();
    };
    EXPECT_EQ(coordinate(), 24);
    EXPECT_EQ(coordinate(), 65);
    EXPECT_EQ(coordinate(), -4);
    EXPECT_EQ(in.U8(), 10);
    EXPECT_EQ(in.U8(), 20);
    EXPECT_EQ(rig.Count(rig.ids.move), 0);

    rig.Metadata(7, {0, 6});
    rig.Metadata(7, {6});
    rig.Metadata(7, {6});
    EXPECT_EQ(rig.Count(rig.ids.metadata), 2);
    rig.Metadata(7, {0, 6, 8});
    EXPECT_EQ(rig.Count(rig.ids.metadata), 1);
    EXPECT_LT(rig.At(rig.ids.player), rig.At(rig.ids.metadata));
    rig.Metadata(1, {0}); // the recorded player
    EXPECT_EQ(rig.Count(rig.ids.metadata), 2);

    // A player that left the list keeps its name for as long as it stands in the world.
    const bool sameId = rig.ids.list == rig.ids.listRemove;
    rig.Unlist(9);
    EXPECT_EQ(rig.Count(rig.ids.list), (sameId ? 2 : 1));
    EXPECT_LT(rig.At(rig.ids.list), rig.At(rig.ids.player));
    EXPECT_TRUE(sameId || rig.At(rig.ids.listRemove) > rig.At(rig.ids.player));
    rig.Destroy(7);
    EXPECT_EQ(rig.Count(rig.ids.list), 0);
    EXPECT_EQ(rig.Count(rig.ids.player), 0);
    EXPECT_EQ(rig.Count(rig.ids.metadata), 1);
}

TEST_P(JavaSessionCacheVersions, InterfaceKeepsTheLastState) {
    const Version version = GetParam();
    Rig rig(version);
    const auto text = [](std::initializer_list<const char*> values) {
        Writer p;
        for (const char* value : values)
            p.String(value);
        return p;
    };
    Writer objective = text({"kills"});
    objective.U8(0);
    rig.Send(rig.ids.objective, objective);
    const auto score = [&](const char* owner, uint8_t action) {
        Writer p = text({owner});
        p.Var(action);
        p.String("kills");
        if (action == 0)
            p.Var(3);
        rig.Send(rig.ids.score, p);
    };
    score("Alex", 0);
    score("Alex", 0);
    score("Steve", 0);
    EXPECT_EQ(rig.Count(rig.ids.score), 2);
    EXPECT_LT(rig.At(rig.ids.objective), rig.At(rig.ids.score));
    score("Steve", 1);
    EXPECT_EQ(rig.Count(rig.ids.score), 1);
    Writer removed = text({"kills"});
    removed.U8(1);
    rig.Send(rig.ids.objective, removed);
    EXPECT_EQ(rig.Count(rig.ids.score), 0);
    EXPECT_EQ(rig.Count(rig.ids.objective), 0);

    const auto team = [&](uint8_t mode, const char* member) {
        Writer p = text({"red"});
        p.U8(mode);
        p.Var(1);
        p.String(member);
        rig.Send(rig.ids.team, p);
    };
    team(3, "Alex"); // unknown team
    EXPECT_EQ(rig.Count(rig.ids.team), 0);
    team(0, "Alex");
    for (int i = 0; i < 5; ++i) {
        team(3, "Steve");
        team(4, "Steve");
    }
    EXPECT_EQ(rig.Count(rig.ids.team), 2);
    team(1, "");
    EXPECT_EQ(rig.Count(rig.ids.team), 0);

    for (int i = 0; i < 3; ++i) {
        Writer time;
        time.U64(100);
        time.U64(200);
        rig.Send(rig.ids.time, time);
    }
    EXPECT_EQ(rig.Count(rig.ids.time), 1);

    const auto slot = [&](uint8_t window, uint16_t index) {
        Writer p;
        p.U8(window);
        if (rig.Modern())
            p.Var(0);
        p.U16(index);
        rig.Send(rig.ids.slot, p);
    };
    slot(0, 36);
    slot(0, 36);
    slot(0, 37);
    slot(3, 1); // another window
    EXPECT_EQ(rig.Count(rig.ids.slot), 2);
    Writer items;
    items.U8(0);
    rig.Send(rig.ids.items, items);
    EXPECT_EQ(rig.Count(rig.ids.slot), 0);
    EXPECT_EQ(rig.Count(rig.ids.items), 1);
}

TEST_P(JavaSessionCacheVersions, PlayerPoseBecomesAPosition) {
    const Version version = GetParam();
    Rig rig(version);
    EXPECT_EQ(rig.Count(rig.ids.position), 0);
    const auto pose = recording::EncodePose(10, 71.62f, -5, 90, 30);
    rig.cache.OnPacket(Dir::ToServer, recording::kPoseRecord, {pose.begin(), pose.end()});
    EXPECT_EQ(test::snapshotRecords(rig.cache).back().id, rig.ids.position);
    const auto placed = rig.Find(rig.ids.position);
    java::Reader in{placed.body};
    EXPECT_EQ(in.F64(), 10);
    EXPECT_NEAR(in.F64(), 70, 1e-4);
    EXPECT_EQ(in.F64(), -5);
    EXPECT_EQ(in.F32(), 90);
    EXPECT_EQ(in.F32(), 30);
    EXPECT_EQ(in.U8(), 0);
    EXPECT_TRUE(version == Version::Release189 ? !in.Remaining() : in.Var() == 0 && !in.Remaining());
}

TEST(JavaSessionCache, SplitsColumnBatches) {
    Rig rig(Version::Release189);
    Writer batch;
    batch.U8(1);
    batch.Var(2);
    for (const int x : {0, 1}) {
        batch.U32(static_cast<uint32_t>(x));
        batch.U32(0);
        batch.U16(1);
    }
    const size_t bytes = java::ColumnBytes(1, true, true);
    for (const uint8_t fill : {uint8_t{3}, uint8_t{4}})
        for (size_t i = 0; i < bytes; ++i)
            batch.U8(fill);
    rig.Send(0x26, batch);
    EXPECT_EQ(rig.Count(0x26), 0);
    EXPECT_EQ(rig.Count(rig.ids.column), 2);
    const auto first = rig.Find(rig.ids.column);
    java::Reader in{first.body};
    EXPECT_EQ(in.U32(), 0);
    EXPECT_EQ(in.U32(), 0);
    EXPECT_EQ(in.U8(), 1);
    EXPECT_EQ(in.U16(), 1);
    const auto data = in.Array();
    ASSERT_EQ(data.size(), bytes);
    EXPECT_EQ(data.front(), 3);
    EXPECT_EQ(data.back(), 3);
    EXPECT_FALSE(in.Remaining());

    // An empty full column unloads.
    Writer unload;
    unload.U32(0);
    unload.U32(0);
    unload.U8(1);
    unload.U16(0);
    unload.Var(0);
    rig.Send(rig.ids.column, unload);
    EXPECT_EQ(rig.Count(rig.ids.column), 1);
}
