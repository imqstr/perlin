#include "../PlayerRig.hpp"
#include "network/java/JavaLegacyText.hpp"
#include "world/movement/java/1.8.9/Collision.hpp"
#include "network/java/JavaMovement.hpp"
#include "network/java/JavaChunks.hpp"
#include "network/java/JavaEntityMetadata.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include <gtest/gtest.h>
#include <cstdlib>
using namespace perlin;
using rig::move189;
using rig::tick189;

namespace {
    struct CarpetWorld : physics::World {
        static uint16_t Raw(int x, int y, int z) {
            if (y == 0)
                return 16;
            if (y == 1 && x == 1 && z == 0)
                return 171 * 16 + 14;
            return 0;
        }
        physics::BlockShape Query(int x, int y, int z) const override {
            return physics::java189::LegacyCollision(Raw(x, y, z), x, y, z, Raw);
        }
    };
    struct FixtureWorld : physics::World {
        int kind = 0;
        std::vector<physics::Box> entities;
        const std::vector<physics::Box>* CollisionEntityBoxes() const override {
            return &entities;
        }
        physics::BlockShape Query(int x, int y, int z) const override {
            physics::BlockShape b;
            if (y == 0 && (kind != 3 || x == 0 && z == 0)) {
                b.boxes.push_back({0, 0, 0, 1, 1, 1});
                b.isAir = false;
            }
            if (kind == 1 && x == 1 && y == 1) {
                b.boxes.push_back({0, 0, 0, 1, 1, 1});
                b.isAir = false;
            }
            if (kind == 2 && x == 1 && y == 1) {
                b.boxes.push_back({0, 0, 0, 1, .5, 1});
                b.isAir = false;
            }
            if (kind == 4 && y == 1) {
                b.fluid = 1;
                b.fluidDepth = 0;
            }
            if (kind == 5 && y == 0)
                b.surface = 1;
            if (kind == 6 && y == 1)
                b.climbable = true;
            return b;
        }
    };
}
TEST(JavaWorld, ReadsTeleportsAndEncodesMovement) {
    using namespace java;
    PositionLook old{{20000000.125, 64, 4.5}, 170, 15, 0}, next;
    Writer tele;
    tele.F64(.03125);
    tele.F64(80);
    tele.F64(-1.25);
    tele.F32(30);
    tele.F32(-20);
    tele.U8(1 | 4 | 8 | 16);
    Reader r{tele.bytes};
    EXPECT_TRUE(ReadPositionLook(r, old, next)) << "relative teleport precision";
    EXPECT_EQ(next.position[0], 20000000.15625);
    EXPECT_EQ(next.position[1], 80);
    EXPECT_EQ(next.position[2], 3.25);
    EXPECT_EQ(next.yaw, 200);
    EXPECT_EQ(next.pitch, -5);
    MovementEncoder enc;
    Writer p;
    EXPECT_EQ(enc.Encode(next, false, p), 6) << "full position look";
    EXPECT_EQ(p.bytes.size(), 33);
    p = {};
    EXPECT_EQ(enc.Encode(next, true, p), 3) << "ground only";
    EXPECT_EQ(p.bytes.size(), 1);
    next.yaw = 180;
    p = {};
    EXPECT_EQ(enc.Encode(next, true, p), 5) << "look only";
    EXPECT_EQ(p.bytes.size(), 9);
    next.position[0] += .03125;
    p = {};
    EXPECT_EQ(enc.Encode(next, true, p), 4) << "position only";
    EXPECT_EQ(p.bytes.size(), 25);
    for (int i = 0; i < 20; i++) {
        p = {};
        EXPECT_EQ(enc.Encode(next, true, p), 3) << "stationary tick";
    }
    p = {};
    EXPECT_EQ(enc.Encode(next, true, p), 4) << "position heartbeat after 20 stationary ticks";
}

TEST(JavaWorld, DecodesColumns) {
    using namespace java;
    const auto j = JavaCell(3, 7, 12), q = PerlinCell(3, 7, 12);
    EXPECT_NE(j, q) << "coordinate fixture";
    Bytes col(ColumnBytes(5, true, true));
    col[j * 2] = 0x31;
    col[j * 2 + 1] = 1;
    col[8192 * 2 + j / 2] = 0xa5;
    col[8192 * 2 + 2048 * 2 + j / 2] = 0xc7;
    col[col.size() - 256 + 12 * 16 + 3] = 42;
    Reader chunk{col};
    bool section = false, light = false, biome = false;
    EXPECT_TRUE(DecodeColumn(
        chunk, 5, true, true,
        [&](int y, const auto& raw) {
            if (y == 0) {
                std::array<uint16_t, 4096> map{};
                ReorderSection(raw, map, [](auto x) {
                    return x;
                });
                section = map[q] == 0x131;
            }
        },
        [&](auto raw) {
            biome = ExpandBiomes(raw)[q] == 42;
        },
        [&](int y, const auto& data) {
            if (y == 0)
                light = data[j] == ((j & 1) ? 0xca : 0x75);
        }));
    EXPECT_TRUE(section) << "asymmetric coordinates and packed lighting";
    EXPECT_TRUE(light);
    EXPECT_TRUE(biome);
}

TEST(JavaWorld, ReadsMetadata) {
    using namespace java;
    Writer meta;
    meta.U8(0);
    meta.U8(0x28);
    meta.U8(0x61);
    meta.F32(12.5f);
    meta.U8(0x82);
    meta.String("Test");
    meta.U8(0xaa);
    meta.U16(276);
    meta.U8(1);
    meta.U16(5);
    meta.U8(0);
    meta.U8(127);
    Reader mr{meta.bytes};
    std::vector<Metadata> m;
    EXPECT_TRUE(ReadMetadata(mr, m)) << "metadata decode";
    ASSERT_EQ(m.size(), 4);
    EXPECT_EQ(m[0].integer, 40);
    EXPECT_EQ(m[1].real, 12.5);
    EXPECT_EQ(m[2].text, "Test");
    EXPECT_EQ(m[3].item.id, 276);
    meta.bytes.pop_back();
    Reader bad{meta.bytes};
    EXPECT_FALSE(ReadMetadata(bad, m)) << "metadata terminator";
}

TEST(JavaWorld, AttributesAndLegacyBlocks) {
    using namespace java;
    EXPECT_NEAR(AttributeValue(.1, {.02, .5, 0}, 1.3), .234, 1e-10) << "attribute operation order";
    EXPECT_EQ(LegacyBlock(44 * 16 + 5), "minecraft:stone_brick_slab") << "legacy state";
    EXPECT_EQ(LegacyProperties(53 * 16 + 6)[1].second, "1");
}

TEST(JavaWorld, WalksAndJumps) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    using rig::move189;
    using rig::tick189;
    FixtureWorld w;
    rig::Walker s;
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    s.vy = -.0784;
    rig::Controls c;
    c.forward = 1;
    for (int i = 0; i < 10; i++)
        tick189(s, c, w);
    EXPECT_GT(s.z, 1.5) << "walk on ground";
    EXPECT_TRUE(s.onGround);
    EXPECT_NEAR(s.y, 1, 1e-9);
    c.jump = true;
    c.sprint = true;
    double before = s.y;
    tick189(s, c, w);
    EXPECT_GT(s.y, before + .4) << "sprint jump";
    EXPECT_GT(s.vy, 0);
    c.jump = false;
    for (int i = 0; i < 30; i++)
        tick189(s, c, w);
    EXPECT_TRUE(s.onGround);
    EXPECT_NEAR(s.y, 1, 1e-9);
}

TEST(JavaWorld, WallsClip) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    FixtureWorld w;
    rig::Walker s;
    w.kind = 1;
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    s.vx = .7;
    s.vy = -.08;
    move189(s, w, s.vx, s.vy, 0, false, false);
    EXPECT_LE(s.x, .700001) << "wall clipping";
    EXPECT_TRUE(s.horizontalCollision);
}

TEST(JavaWorld, StepsOntoSlabs) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    FixtureWorld w;
    rig::Walker s;
    w.kind = 2;
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    s.vx = .7;
    s.vy = -.08;
    move189(s, w, s.vx, s.vy, 0, false, false);
    EXPECT_GT(s.x, 1) << "half slab step";
    EXPECT_NEAR(s.y, 1.5, 1e-8);
}

TEST(JavaWorld, SneakingHoldsTheLedge) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    FixtureWorld w;
    rig::Walker s;
    w.kind = 3;
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    s.vx = 1;
    s.vy = -.08;
    move189(s, w, s.vx, s.vy, 0, true, false);
    EXPECT_LT(s.x, 1.31) << "sneak ledge";
}

TEST(JavaWorld, JumpsInWater) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    FixtureWorld w;
    rig::Walker s;
    rig::Controls c;
    w.kind = 4;
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.vy = 0;
    c = {};
    c.jump = true;
    tick189(s, c, w);
    EXPECT_TRUE(s.inWater) << "water jump";
    EXPECT_GT(s.y, 1);
}

TEST(JavaWorld, SlimeBounces) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    FixtureWorld w;
    rig::Walker s;
    w.kind = 5;
    s = {};
    s.x = s.z = .5;
    s.y = 1.1;
    s.vy = -.4;
    move189(s, w, 0, s.vy, 0, false, false);
    EXPECT_GT(s.vy, 0) << "slime rebound";
    EXPECT_TRUE(s.onGround);
}

TEST(JavaWorld, SneakingHoldsTheLadder) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    FixtureWorld w;
    rig::Walker s;
    rig::Controls c;
    w.kind = 6;
    s = {};
    s.x = s.z = .5;
    s.y = 1.5;
    s.vy = -.5;
    c = {};
    c.sneak = true;
    tick189(s, c, w);
    EXPECT_TRUE(s.onClimbable) << "ladder sneak hold";
    EXPECT_GE(s.y, 1.49);
}

TEST(JavaWorld, FormatCodesResetStyles) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    const std::string styled = "\xc2\xa7"
                               "lBED \xc2\xa7"
                               "eWARS";
    const std::string normal = "\xc2\xa7"
                               "lBED \xc2\xa7"
                               "r\xc2\xa7"
                               "eWARS";
    EXPECT_EQ(LegacyDisplayText(styled), normal) << "Java color resets active styles, idempotent";
    EXPECT_EQ(LegacyDisplayText(normal), normal);
    EXPECT_EQ(LegacyDisplayText("\xc2\xa7"
                                "e\xc2\xa7"
                                "lBED WARS"),
              "\xc2\xa7"
              "e\xc2\xa7"
              "lBED WARS")
        << "Java color followed by explicit bold stays active";
}

TEST(JavaWorld, CarpetsKeepTheExactBox) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    rig::Walker s;
    CarpetWorld carpet;
    for (int i = 0; i < 100; ++i) {
        s = {};
        s.x = s.z = .5;
        s.y = 1;
        s.onGround = true;
        s.vy = -.0784;
        move189(s, carpet, .7, s.vy, 0, false, false);
        EXPECT_TRUE(s.hasBox) << "carpet step and ground state";
        EXPECT_TRUE(s.onGround);
        EXPECT_FALSE(s.horizontalCollision);
        EXPECT_NEAR(s.y, 1.0625, 1e-10);
        const auto box = s.box;
        move189(s, carpet, .4, -.0784, 0, false, false);
        EXPECT_TRUE(s.onGround) << "persistent exact box while crossing carpet";
        EXPECT_EQ(s.box.x0, box.x0 + .4);
        EXPECT_NEAR(s.y, 1.0625, 1e-10);
        move189(s, carpet, .8, -.0784, 0, false, false);
        move189(s, carpet, .2, -.0784, 0, false, false);
        EXPECT_TRUE(s.onGround) << "carpet exit returns to ground";
        EXPECT_NEAR(s.y, 1, 1e-10);
        EXPECT_FALSE(s.horizontalCollision);
    }
}

TEST(JavaWorld, MobsDoNotPush) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    // Living entity contact is not locally solid and must not invent momentum.
    FixtureWorld empty, occupied;
    for (const char* type :
         {"minecraft:player", "minecraft:zombie", "minecraft:armor_stand", "minecraft:minecart"}) {
        if (auto b = SolidEntityBox(type, .5, 1, 1.5))
            occupied.entities.push_back(*b);
    }
    for (int pass = 0; pass < 100; ++pass) {
        rig::Walker reference{}, contact{};
        reference.x = contact.x = .5;
        reference.z = contact.z = .5;
        reference.y = contact.y = 1;
        reference.onGround = contact.onGround = true;
        reference.vy = contact.vy = -.0784;
        rig::Controls walk;
        walk.forward = 1;
        for (int i = 0; i < 20; ++i) {
            tick189(reference, walk, empty);
            tick189(contact, walk, occupied);
            EXPECT_EQ(reference.x, contact.x) << "no artificial Java mob push";
            EXPECT_EQ(reference.y, contact.y);
            EXPECT_EQ(reference.z, contact.z);
            EXPECT_EQ(reference.vx, contact.vx);
            EXPECT_EQ(reference.vz, contact.vz);
        }
    }
}

TEST(JavaWorld, BoatsAreSolid) {
    using namespace java;
    using namespace physics;
    using namespace physics::java189;
    rig::Walker s;
    // Living entity contact is not locally solid and must not invent momentum.
    FixtureWorld empty, occupied;
    // A boat has a real collision box and cannot be passed through horizontally
    // when its top is above the player's step height.
    occupied.entities.push_back(*SolidEntityBox("minecraft:boat", 1.75, 1.125, .5));
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    s.vx = .7;
    s.vy = -.0784;
    move189(s, occupied, s.vx, s.vy, 0, false, false);
    EXPECT_TRUE(s.horizontalCollision) << "boat wall collision";
    EXPECT_EQ(s.vx, 0);
    EXPECT_NEAR(s.x, (1 - kHalfWidth), 1e-9);
    s = {};
    s.x = 1.75;
    s.z = .5;
    s.y = 2;
    s.vy = -.5;
    move189(s, occupied, 0, s.vy, 0, false, false);
    EXPECT_TRUE(s.onGround) << "land on boat";
    EXPECT_NEAR(s.y, (1.125 + double(.6f)), 1e-9);
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.vx = 1;
    move189(s, occupied, 1, 0, 0, false, true);
    EXPECT_NEAR(s.x, 1.5, 1e-9) << "spectator ignores boats";
    EXPECT_FALSE(s.horizontalCollision);
}
