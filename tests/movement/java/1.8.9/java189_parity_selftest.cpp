#include "../PlayerRig.hpp"
#include "world/movement/java/1.8.9/Collision.hpp"
#include "world/movement/java/1.8.9/Physics.hpp"
#include "world/level/Level.hpp"
#include "network/java/JavaTextures.hpp"
#include "network/java/JavaLegacyBlocks.hpp"
#include "network/java/JavaTeams.hpp"
#include <gtest/gtest.h>
#include <map>
#include <array>
#include <cmath>
#include <cstdlib>
#include <random>
using namespace perlin;
using namespace perlin::physics;
using namespace perlin::physics::java189;
using rig::move189;
using rig::sprint189;
using rig::tick189;

namespace {
    bool Close(double a, double b) {
        return std::abs(a - b) < 1e-7;
    }
    uint16_t Raw(int id, int meta = 0) {
        return static_cast<uint16_t>(id * 16 + meta);
    }
    struct LegacyWorld : World {
        std::map<std::array<int, 3>, uint16_t> blocks;
        bool ground = false;
        bool loaded = true;
        mutable size_t queries = 0;
        bool CollisionChunkReady(int, int) const override {
            return loaded;
        }
        uint16_t Get(int x, int y, int z) const {
            auto i = blocks.find({x, y, z});
            return i != blocks.end() ? i->second : ground && y == 0 ? Raw(1) : 0;
        }
        BlockShape Query(int x, int y, int z) const override {
            ++queries;
            return LegacyCollision(Get(x, y, z), x, y, z, [&](int a, int b, int c) {
                return Get(a, b, c);
            });
        }
    };
    std::string Base64(std::string_view in) {
        constexpr std::string_view alphabet =
            "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        for (size_t i = 0; i < in.size(); i += 3) {
            unsigned n = static_cast<unsigned char>(in[i]) << 16;
            if (i + 1 < in.size())
                n |= static_cast<unsigned char>(in[i + 1]) << 8;
            if (i + 2 < in.size())
                n |= static_cast<unsigned char>(in[i + 2]);
            out += alphabet[(n >> 18) & 63];
            out += alphabet[(n >> 12) & 63];
            out += i + 1 < in.size() ? alphabet[(n >> 6) & 63] : '=';
            out += i + 2 < in.size() ? alphabet[n & 63] : '=';
        }
        return out;
    }
}
TEST(Java189Parity, SlabSnowAndStairShapes) {
    LegacyWorld w;
    auto shape = [&](int id, int m = 0) {
        w.blocks[{0, 1, 0}] = Raw(id, m);
        return w.Query(0, 1, 0);
    };
    EXPECT_TRUE(shape(0).Empty());
    EXPECT_TRUE(shape(30).Empty());
    EXPECT_TRUE(shape(30).web);
    EXPECT_EQ(shape(8, 5).fluidDepth, 5) << "water level";
    for (int m = 0; m < 16; m++) {
        auto b = shape(44, m).boxes.at(0);
        EXPECT_NEAR(b.y0, (m & 8) ? 0.5 : 0, 1e-7) << "slab metadata";
        EXPECT_NEAR(b.y1, (m & 8) ? 1 : 0.5, 1e-7);
    }
    for (int m = 0; m < 8; m++) {
        auto b = shape(78, m);
        EXPECT_TRUE(m == 0 ? b.Empty() : Close(b.boxes.at(0).y1, m / 8.0)) << "snow layer";
    }
    for (int m = 0; m < 8; m++) {
        auto b = shape(53, m);
        EXPECT_EQ(b.boxes.size(), 3) << "straight stair three boxes";
        double volume = 0;
        for (auto a : b.boxes)
            volume += (a.x1 - a.x0) * (a.y1 - a.y0) * (a.z1 - a.z0);
        EXPECT_NEAR(volume, .75, 1e-7) << "stair volume";
    }
    w.blocks[{1, 1, 0}] = Raw(53, 2);
    EXPECT_EQ(shape(53, 0).boxes.size(), 2) << "outer stair corner";
    w.blocks.clear();
    w.blocks[{-1, 1, 0}] = Raw(53, 2);
    EXPECT_EQ(shape(53, 0).boxes.size(), 4) << "inner stair corner";
    w.blocks.clear();
}

TEST(Java189Parity, DoorShapes) {
    LegacyWorld w;
    auto shape = [&](int id, int m = 0) {
        w.blocks[{0, 1, 0}] = Raw(id, m);
        return w.Query(0, 1, 0);
    };
    w.blocks[{0, 2, 0}] = Raw(64, 8);
    auto b = shape(64, 0).boxes[0];
    EXPECT_NEAR(b.x1, 3.0 / 16, 1e-7) << "closed door";
    EXPECT_NEAR(w.Query(0, 2, 0).boxes[0].x1, b.x1, 1e-7) << "upper half follows lower";
    b = shape(64, 4).boxes[0];
    EXPECT_NEAR(b.z1, 3.0 / 16, 1e-7) << "open door left hinge";
    w.blocks[{0, 2, 0}] = Raw(64, 9);
    b = w.Query(0, 1, 0).boxes[0];
    EXPECT_NEAR(b.z0, 13.0 / 16, 1e-7) << "open door right hinge";
}

TEST(Java189Parity, GateFenceAndPaneShapes) {
    LegacyWorld w;
    auto shape = [&](int id, int m = 0) {
        w.blocks[{0, 1, 0}] = Raw(id, m);
        return w.Query(0, 1, 0);
    };
    w.blocks.clear();
    EXPECT_TRUE(shape(107, 4).Empty()) << "open gate";
    EXPECT_NEAR(shape(107).boxes[0].y1, 1.5, 1e-7) << "closed gate";
    w.blocks[{1, 1, 0}] = Raw(1);
    auto f = shape(85);
    EXPECT_EQ(f.boxes[0].x1, 1) << "fence connection";
    EXPECT_EQ(f.boxes[0].y1, 1.5);
    w.blocks.clear();
    ASSERT_EQ(shape(102).boxes.size(), 2) << "isolated pane";
    w.blocks[{1, 1, 0}] = Raw(20);
    ASSERT_EQ(shape(102).boxes.size(), 1) << "pane connected to glass";
    EXPECT_EQ(shape(102).boxes[0].x1, 1);
    w.blocks.clear();
}

TEST(Java189Parity, SurfaceProperties) {
    LegacyWorld w;
    auto shape = [&](int id, int m = 0) {
        w.blocks[{0, 1, 0}] = Raw(id, m);
        return w.Query(0, 1, 0);
    };
    EXPECT_NEAR(shape(81).boxes[0].y1, .9375, 1e-7);
    EXPECT_NEAR(shape(88).speedFactor, .4, 1e-7) << "soul sand";
    EXPECT_NEAR(shape(88).boxes[0].y1, .875, 1e-7);
    EXPECT_NEAR(shape(165).friction, .8, 1e-7) << "slime friction";
    EXPECT_NEAR(shape(79).friction, .98, 1e-7) << "ice friction";
    EXPECT_TRUE(shape(65, 2).climbable);
}

TEST(Java189Parity, CocoaShapes) {
    LegacyWorld w;
    auto shape = [&](int id, int m = 0) {
        w.blocks[{0, 1, 0}] = Raw(id, m);
        return w.Query(0, 1, 0);
    };
    for (int age = 0; age < 3; ++age)
        for (int facing = 0; facing < 4; ++facing) {
            auto pod = shape(127, age * 4 + facing);
            ASSERT_EQ(pod.boxes.size(), 1) << "cocoa collision exists";
            auto a = pod.boxes[0];
            const double width = (4 + 2 * age) / 16.0, low = (1 - width) / 2, high = (1 + width) / 2;
            const double expected[4][4] = {{low, 15.0 / 16 - width, high, 15.0 / 16},
                                           {1.0 / 16, low, 1.0 / 16 + width, high},
                                           {low, 1.0 / 16, high, 1.0 / 16 + width},
                                           {15.0 / 16 - width, low, 15.0 / 16, high}};
            auto e = expected[facing];
            EXPECT_NEAR(a.x0, e[0], 1e-7) << "cocoa age and orientation";
            EXPECT_NEAR(a.z0, e[1], 1e-7);
            EXPECT_NEAR(a.x1, e[2], 1e-7);
            EXPECT_NEAR(a.z1, e[3], 1e-7);
            EXPECT_NEAR(a.y0, (7 - 2 * age) / 16.0, 1e-7);
            EXPECT_NEAR(a.y1, .75, 1e-7);
        }
    EXPECT_FALSE(OpaqueCube(127)) << "cocoa is not opaque";
}

TEST(Java189Parity, WallShapes) {
    LegacyWorld w;
    auto shape = [&](int id, int m = 0) {
        w.blocks[{0, 1, 0}] = Raw(id, m);
        return w.Query(0, 1, 0);
    };
    for (int mask = 0; mask < 16; ++mask) {
        w.blocks.clear();
        constexpr int dx[] = {-1, 1, 0, 0}, dz[] = {0, 0, -1, 1};
        for (int i = 0; i < 4; ++i)
            if (mask & (1 << i))
                w.blocks[{dx[i], 1, dz[i]}] = Raw(139);
        auto wall = shape(139);
        ASSERT_EQ(wall.boxes.size(), 1) << "wall single collision box";
        auto a = wall.boxes[0];
        const double xlo = mask == 12 ? .3125 : .25, zlo = mask == 3 ? .3125 : .25;
        EXPECT_NEAR(a.x0, mask & 1 ? 0 : xlo, 1e-7) << "wall connection mask";
        EXPECT_NEAR(a.x1, mask & 2 ? 1 : 1 - xlo, 1e-7);
        EXPECT_NEAR(a.z0, mask & 4 ? 0 : zlo, 1e-7);
        EXPECT_NEAR(a.z1, mask & 8 ? 1 : 1 - zlo, 1e-7);
        EXPECT_NEAR(a.y1, 1.5, 1e-7);
    }
    w.blocks.clear();
}

TEST(Java189Parity, LevelKeepsRawStates) {
    // Raw legacy states survive renderer aliases and partial updates, and follow Level ownership.
    Level level;
    EXPECT_FALSE(level.HasJavaStates()) << "bedrock fast path";
    EXPECT_TRUE(level.EnsureChunk(-1, 2)) << "create column";
    JavaChunkStates raw;
    auto section = std::make_shared<JavaChunkStates::Section>();
    (*section)[(7 * 16 + 4) * 16 + 13] = Raw(53, 1);
    raw.sections[1] = section;
    level.SetJavaStates(-1, 2, raw, 2, true);
    EXPECT_EQ(level.GetJavaBlock(-3, 23, 36), Raw(53, 1)) << "negative chunk coordinates";
    JavaBlockSnapshotReader oldReader(level);
    EXPECT_EQ(oldReader.Get(-3, 23, 36), Raw(53, 1)) << "snapshot negative coordinates";
    EXPECT_FALSE(oldReader.Get(0, 23, 36)) << "snapshot missing chunk";
    EXPECT_EQ(oldReader.Get(-3, -1, 36), 0) << "snapshot vertical bounds";
    EXPECT_EQ(oldReader.Get(-3, 256, 36), 0);
    level.SetJavaBlock(-3, 23, 36, 0, Raw(53, 6));
    EXPECT_EQ(level.GetJavaBlock(-3, 23, 36), Raw(53, 6)) << "same mapped ID raw change and immutable COW";
    EXPECT_EQ((*section)[(7 * 16 + 4) * 16 + 13], Raw(53, 1));
    JavaBlockSnapshotReader newReader(level);
    EXPECT_EQ(newReader.Get(-3, 23, 36), Raw(53, 6)) << "new scoped reader observes COW update";
    EXPECT_EQ(oldReader.Get(-3, 23, 36), Raw(53, 1));
    level.SetJavaBlock(-3, 23, 36, 0, Raw(53, 6), 2874);
    const auto firstShape = level.JavaStatesSnapshot(-1, 2);
    level.SetJavaBlock(-3, 23, 36, 0, Raw(53, 6), 2875);
    const auto secondShape = level.JavaStatesSnapshot(-1, 2);
    EXPECT_EQ(firstShape->WireState(-3, 23, 36), 2874)
        << "wire state updates survive identical render and legacy IDs";
    EXPECT_EQ(secondShape->WireState(-3, 23, 36), 2875);
    EXPECT_EQ(firstShape->sections[1], secondShape->sections[1]) << "unchanged legacy section is shared";
    EXPECT_EQ(secondShape->WireState(-4, 23, 36), UINT16_MAX) << "unspecified state is distinct from air";

    level.SetJavaStates(-1, 2, {}, 4, false);
    EXPECT_EQ(level.JavaStatesSnapshot(-1, 2)->WireState(-3, 23, 36), 2875) << "partial keeps wire section";
    EXPECT_EQ(level.GetJavaBlock(-3, 23, 36), Raw(53, 6)) << "partial section retains prior data";
    const JavaPiston piston{{{-3, 23, 36}, 1, 5, true, false}, 1, 16};
    level.SetJavaBlock(-3, 23, 36, 1, 16, 2065, &piston);
    const auto initial = level.JavaStatesSnapshot(-1, 2);
    level.SetJavaBlock(-3, 23, 36, 0, 0, 2065);
    EXPECT_EQ(level.AdvanceJavaPistons().size(), 1) << "matching placeholder preserves the piston";
    const auto half = level.JavaStatesSnapshot(-1, 2);
    EXPECT_EQ(initial->PistonAt(-3, 23, 36)->block.tick, 0) << "piston tick preserves the previous snapshot";
    EXPECT_EQ(half->PistonAt(-3, 23, 36)->block.tick, 1);
    EXPECT_EQ(initial->wireSections[1], half->wireSections[1]) << "piston age shares the wire section";
    level.SetJavaBlock(-3, 23, 36, 0, 0, 0);
    EXPECT_TRUE(level.AdvanceJavaPistons().empty()) << "server correction cancels the piston";
    EXPECT_FALSE(level.JavaStatesSnapshot(-1, 2)->PistonAt(-3, 23, 36));

    level.SetJavaBlock(-3, 23, 36, 1, 16, 2065, &piston);
    for (int tick = 0; tick < 7; ++tick) {
        EXPECT_EQ(level.AdvanceJavaPistons().size(), (tick < 2 ? 1 : 0)) << "only two ticks displace players";
        EXPECT_EQ(level.JavaStatesSnapshot(-1, 2)->WireState(-3, 23, 36), 2065) << "short client retention";
    }
    level.AdvanceJavaPistons();
    EXPECT_EQ(level.JavaStatesSnapshot(-1, 2)->WireState(-3, 23, 36), 1) << "payload settles after retention";
    level.SetJavaBlock(-3, 23, 36, 1, 16, 2065, &piston);
    level.SetJavaStates(-1, 2, {}, 0, true);
    EXPECT_TRUE(level.AdvanceJavaPistons().empty()) << "a replacement column drops piston motion";
    EXPECT_EQ(level.GetJavaBlock(-3, 23, 36), 0) << "full section clears prior data";
    Level next;
    next.TakeFrom(level);
    EXPECT_TRUE(next.HasJavaStates()) << "world transfer";
    EXPECT_FALSE(level.HasJavaStates());
    next.Clear();
    EXPECT_FALSE(next.HasJavaStates()) << "clear returns to bedrock fast path";
    EXPECT_FALSE(next.GetJavaBlock(-3, 23, 36));
}

TEST(Java189Parity, FirstTicksOnTheGround) {
    LegacyWorld w;
    // Tick reference constants and web/soul-sand movement ordering.
    w.blocks.clear();
    w.ground = true;
    rig::Walker s;
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    s.vy = -.0784;
    rig::Controls c;
    c.forward = 1;
    tick189(s, c, w);
    const float fr = .6f * .91f;
    float accel = .1f * (.16277136f / (fr * fr * fr));
    EXPECT_NEAR(s.z, .5 + (.98f * accel), 1e-7) << "first flat ground tick";
    EXPECT_NEAR(s.vz, (.98f * accel) * fr, 1e-7);
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.onGround = true;
    c = {};
    c.jump = true;
    tick189(s, c, w);
    EXPECT_NEAR(s.y, 1 + double(.42f), 1e-7) << "first jump tick";
    EXPECT_NEAR(s.vy, (double(.42f) - .08) * .98f, 1e-7);
}

TEST(Java189Parity, WebAndSoulSand) {
    LegacyWorld w;
    w.ground = true;
    rig::Walker s;
    w.blocks[{0, 1, 0}] = Raw(30);
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    s.vx = .1;
    move189(s, w, .1, 0, 0, false, false);
    EXPECT_TRUE(s.stuck) << "web schedules next motion";
    EXPECT_NEAR(s.x, .6, 1e-7);
    move189(s, w, .1, 0, 0, false, false);
    EXPECT_NEAR(s.x, .625, 1e-7) << "web next motion quarter speed";
    EXPECT_NEAR(s.vx, 0, 1e-7);
    w.blocks.clear();
    w.blocks[{0, 0, 0}] = Raw(88);
    s = {};
    s.x = s.z = .5;
    s.y = .875;
    s.vx = .1;
    move189(s, w, .1, 0, 0, false, false);
    EXPECT_NEAR(s.vx, .04, 1e-7) << "soul sand callback";
}

TEST(Java189Parity, WaterCurrent) {
    LegacyWorld w;
    w.ground = true;
    rig::Walker s;
    rig::Controls c;
    w.blocks.clear();
    w.blocks[{0, 1, 0}] = Raw(8, 0);
    w.blocks[{1, 1, 0}] = Raw(8, 3);
    s = {};
    s.x = s.z = .5;
    s.y = 1;
    c = {};
    auto water = rig::sense189(s, w);
    EXPECT_TRUE(water.water) << "water current direction";
    EXPECT_GT(water.pushX, 0);
    tick189(s, c, w);
    EXPECT_GT(s.x, .5) << "water current acceleration";
}

TEST(Java189Parity, TextureProperties) {
    using namespace perlin::java;
    EXPECT_EQ(CanonicalUuid("ABCDEF01234567890123456789ABCDEF"), "abcdef01-2345-6789-0123-456789abcdef")
        << "uuid format";
    EXPECT_TRUE(DefaultSlim("00000000-0000-0000-0000-000000000001")) << "UUID Steve/Alex parity";
    EXPECT_FALSE(DefaultSlim("00000000-0000-0000-0000-000000000000"));
    std::string hash(64, 'a');
    std::string url = "http://textures.minecraft.net/texture/" + hash;
    EXPECT_EQ(TexturePath(url), "/texture/" + hash) << "legacy CDN upgraded";
    EXPECT_TRUE(TexturePath("https://textures.minecraft.net.evil.test/texture/" + hash).empty())
        << "host rejection";
    EXPECT_TRUE(TexturePath(url + "?token=x").empty()) << "query rejection";
    const auto tex = ParseTextures(
        Base64(
            "{\"textures\":{\"SKIN\":{\"url\":\"" + url +
            "\",\"metadata\":{\"model\":\"slim\"}},\"CAPE\":{\"url\":\"https://textures.minecraft.net/texture/" +
            std::string(64, 'b') + "\"}}}"),
        "00000000-0000-0000-0000-000000000000");
    EXPECT_TRUE(tex.slim) << "skin and cape property decode";
    EXPECT_EQ(tex.skin, "/texture/" + hash);
    EXPECT_EQ(tex.cape, "/texture/" + std::string(64, 'b'));
    std::string decoded;
    EXPECT_FALSE(DecodeTextureBase64("b===", decoded)) << "base64 validation";
    EXPECT_FALSE(DecodeTextureBase64("YQ==YQ==", decoded));
    EXPECT_TRUE(DecodeTextureBase64("YQ==", decoded));
    EXPECT_EQ(decoded, "a");
    std::string png("\x89PNG\r\n\x1a\n", 8);
    png.resize(33);
    png[11] = 13;
    png.replace(12, 4, "IHDR");
    png[19] = 64;
    png[23] = 64;
    EXPECT_TRUE(ValidTexturePng(png, false)) << "PNG size check";
    EXPECT_FALSE(ValidTexturePng(png, true));
    png[23] = 32;
    EXPECT_TRUE(ValidTexturePng(png, true)) << "legacy skin and cape size";
    EXPECT_TRUE(ValidTexturePng(png, false));
    png[16] = 127;
    EXPECT_FALSE(ValidTexturePng(png, false)) << "oversized texture rejected";
}

TEST(Java189Parity, RendersTheShapesOfTheCollision) {
    LegacyWorld w;
    using namespace perlin::java;
    // Actual legacy metadata and context: rendering must select the same shapes as collision.
    auto prop = [](const Properties& p, std::string_view key) {
        for (const auto& [k, v] : p)
            if (k == key)
                return v;
        return std::string{};
    };
    const auto empty = [](int, int, int) {
        return uint16_t(0);
    };
    for (int meta = 0; meta < 16; ++meta) {
        auto bed = LegacyProperties(Raw(26, meta));
        EXPECT_EQ(prop(bed, "head_piece_bit"), std::to_string((meta >> 3) & 1)) << "bed half";
        EXPECT_EQ(prop(bed, "direction"), std::to_string(meta & 3));
        auto button = LegacyProperties(Raw(77, meta));
        constexpr int faces[] = {0, 5, 4, 3, 2, 1, 1, 1};
        EXPECT_EQ(prop(button, "facing_direction"), std::to_string(faces[meta & 7])) << "button face";
        EXPECT_EQ(prop(button, "button_pressed_bit"), std::to_string((meta >> 3) & 1));
    }
    auto stairs = LegacyAppearance(Raw(53), [](int x, int y, int z) {
        return x == 1 && y == 0 && z == 0 ? Raw(53, 2) : uint16_t(0);
    });
    EXPECT_TRUE(prop(stairs.second, "corner").starts_with("outer_")) << "outer stair render state";
    stairs = LegacyAppearance(Raw(53), [](int x, int y, int z) {
        return x == -1 && y == 0 && z == 0 ? Raw(53, 2) : uint16_t(0);
    });
    EXPECT_TRUE(prop(stairs.second, "corner").starts_with("inner_")) << "inner stair render state";
    EXPECT_EQ(prop(LegacyAppearance(Raw(53), empty).second, "corner"), "none")
        << "straight stair render state";
    auto fence = LegacyAppearance(Raw(85), [](int x, int y, int z) {
        return x == 1 && y == 0 && z == 0 ? Raw(1) : uint16_t(0);
    });
    EXPECT_EQ(prop(fence.second, "connection_east"), "1") << "fence faces";
    EXPECT_EQ(prop(fence.second, "connection_west"), "0");
    for (int low = 0; low < 8; ++low)
        for (int upper = 8; upper < 12; ++upper) {
            auto a = LegacyAppearance(Raw(64, low), [&](int, int y, int) {
                return y == 1 ? Raw(64, upper) : uint16_t(0);
            });
            auto b = LegacyAppearance(Raw(64, upper), [&](int, int y, int) {
                return y == -1 ? Raw(64, low) : uint16_t(0);
            });
            EXPECT_EQ(prop(a.second, "cardinal_direction"), prop(b.second, "cardinal_direction"))
                << "door halves agree";
            EXPECT_EQ(prop(a.second, "open_bit"), prop(b.second, "open_bit"));
            EXPECT_EQ(prop(a.second, "door_hinge_bit"), prop(b.second, "door_hinge_bit"));
        }
}

TEST(Java189Parity, FlightControls) {
    LegacyWorld w;
    rig::Walker s;
    rig::Controls c;
    using namespace perlin::java;
    w.blocks.clear();
    w.ground = false;
    s = {};
    s.x = s.z = .5;
    s.y = 10;
    c = {};
    c.flying = true;
    c.sneak = true;
    tick189(s, c, w);
    EXPECT_NEAR(s.y, 10 - double(3.f * c.flySpeed), 1e-7) << "flight sneak descends";
    s = {};
    s.x = s.z = .5;
    s.y = 10;
    c.jump = true;
    tick189(s, c, w);
    EXPECT_NEAR(s.y, 10, 1e-7) << "flight up/down cancels";
    s = {};
    s.x = s.z = .5;
    s.y = 10;
    c = {};
    c.flying = true;
    c.forward = 1;
    tick189(s, c, w);
    double forwardFlight = s.z - .5;
    s = {};
    s.x = s.z = .5;
    s.y = 10;
    c.sneak = true;
    tick189(s, c, w);
    EXPECT_NEAR(s.z - .5, forwardFlight * .3, 1e-7) << "flight sneak horizontal movement";
}

TEST(Java189Parity, TeamsKeepInvisibleMembers) {
    using namespace perlin::java;
    TeamBook book;
    TeamUpdate team;
    team.id = "sidebar";
    team.mode = 0;
    team.prefix = "Prefix";
    team.suffix = "Suffix";
    const std::string marker = " \xf0\x9f\x92\xa3";
    team.members = {marker};
    book.Apply(team);
    EXPECT_EQ(book.FormatSidebar(marker), "Prefix Suffix") << "scoreboard invisible identity preserved";
    EXPECT_NE(book.Find(marker), nullptr);
    EXPECT_EQ(LegacySidebarKey("abc\xe2\x96\xa0"), "abc\xe2\x96\xa0") << "legacy BMP glyph retained";
}

TEST(Java189Parity, OnlyBoatsAreSolid) {
    using namespace perlin::java;
    for (const auto* type :
         {"minecraft:player", "minecraft:zombie", "minecraft:villager", "minecraft:armor_stand",
          "minecraft:minecart", "minecraft:falling_block", "minecraft:ender_crystal"})
        EXPECT_FALSE(SolidEntityBox(type, 1, 1, 1)) << "non-solid Java entity";
    const auto boat = SolidEntityBox("minecraft:boat", 1, 1, 1);
    ASSERT_TRUE(boat) << "vanilla boat collision dimensions";
    EXPECT_EQ(boat->x0, .25);
    EXPECT_EQ(boat->x1, 1.75);
    EXPECT_EQ(boat->y0, 1);
    EXPECT_EQ(boat->y1, 1 + double(.6f));
}

TEST(Java189Parity, SprintTransitions) {
    using namespace perlin::java;
    // EntityPlayerSP sprint transition order: double tap, item slowdown, collision, timer refresh.
    bool sprint = false;
    int duration = 0, tap = 0;
    sprint189(sprint, duration, tap, false, false, 1, true, false, false, true, false, false);
    EXPECT_FALSE(sprint) << "first forward tap arms sprint";
    EXPECT_EQ(tap, 7);
    sprint189(sprint, duration, tap, false, true, 0, true, false, false, true, false, false);
    sprint189(sprint, duration, tap, false, false, 1, true, false, false, true, false, false);
    EXPECT_TRUE(sprint) << "second forward tap starts sprint";
    EXPECT_EQ(duration, 600);
    sprint189(sprint, duration, tap, false, true, .2f, true, false, false, true, true, false);
    EXPECT_FALSE(sprint) << "using item stops sprint and clears tap timer";
    EXPECT_EQ(duration, 0);
    EXPECT_EQ(tap, 0);
    sprint189(sprint, duration, tap, true, false, 1, true, false, false, true, false, false);
    EXPECT_FALSE(sprint) << "releasing sneak does not arm double tap";
    EXPECT_EQ(tap, 0);
    sprint189(sprint, duration, tap, false, false, 1, true, true, true, true, false, false);
    EXPECT_FALSE(sprint) << "wall collision stops sprint even with key held";
    EXPECT_EQ(duration, 0);
    sprint189(sprint, duration, tap, false, true, 1, false, false, true, true, false, false);
    EXPECT_TRUE(sprint) << "sprint key works in air";
    EXPECT_EQ(duration, 600);
    duration = 1;
    sprint189(sprint, duration, tap, false, true, 1, false, false, true, true, false, false);
    EXPECT_TRUE(sprint) << "sprint timeout restarts with held key";
    EXPECT_EQ(duration, 600);
    sprint189(sprint, duration, tap, false, true, 1, true, false, true, false, false, false);
    EXPECT_FALSE(sprint) << "hunger stops sprint";
    EXPECT_EQ(duration, 0);
    sprint189(sprint, duration, tap, false, false, 1, true, false, true, true, false, true);
    EXPECT_FALSE(sprint) << "blindness prevents starting sprint";
}

TEST(Java189Parity, FluidsUseWholeCells) {
    LegacyWorld w;
    rig::Walker s;
    rig::Controls c;
    using namespace perlin::java;
    // World.handleMaterialAcceleration uses integer-cell bounds, not an AABB
    // intersection with the fluid's fractional surface; fall distance resets in water.
    w.blocks.clear();
    w.ground = false;
    w.blocks[{0, 1, 0}] = Raw(8, 7);
    s = {};
    s.x = s.z = .5;
    s.y = 1.2;
    EXPECT_TRUE(rig::sense189(s, w).water) << "shallow flowing water uses integer cell bounds";
    w.loaded = false;
    EXPECT_TRUE(rig::sense189(s, w).water) << "a missing chunk nearby does not hide the water that is loaded";
    w.loaded = true;
    s.fallDistance = 9;
    c = {};
    tick189(s, c, w);
    EXPECT_TRUE(s.inWater) << "water resets accumulated fall distance";
    EXPECT_EQ(s.fallDistance, 0);
    w.blocks.clear();
    w.blocks[{0, 1, 0}] = Raw(10, 7);
    s = {};
    s.x = s.z = .5;
    s.y = 1.2;
    EXPECT_TRUE(rig::sense189(s, w).lava) << "lava material detection uses integer bounds";
}

TEST(Java189Parity, FlightDropsTinyVelocities) {
    LegacyWorld w;
    rig::Walker s;
    rig::Controls c;
    using namespace perlin::java;
    w.ground = false;
    w.blocks.clear();
    s = {};
    s.x = s.z = .5;
    s.y = 10;
    s.vy = .003;
    c = {};
    c.flying = true;
    tick189(s, c, w);
    EXPECT_EQ(s.y, 10) << "creative flight zeroes tiny velocity before moving";
    EXPECT_EQ(s.vy, 0);
    s = {};
    s.x = s.z = .5;
    s.y = 10;
    c = {};
    c.flying = true;
    c.jump = true;
    c.flySpeed = .001f;
    tick189(s, c, w);
    EXPECT_EQ(s.y, 10) << "creative vertical input precedes velocity cutoff";
    EXPECT_EQ(s.vy, 0);
}

TEST(Java189Parity, AppearanceKeysMatchTheResolver) {
    using namespace perlin::java;
    // Compare the compact appearance key with the original string resolver for
    // all contextual metadata and mixed neighborhoods, including invalid states.
    std::mt19937 random(0x189);
    const int ids[] = {0,   1,   5,   18,  20,  51,  53,  64,  67,  71,  85, 95,
                       101, 102, 107, 113, 139, 160, 166, 175, 183, 188, 193};
    int keyCases = 0;
    for (int id = 0; id <= 197; ++id)
        for (int meta = 0; meta < 16; ++meta)
            if (ContextualBlock(Raw(id, meta)))
                for (int pass = 0; pass < 80; ++pass) {
                    std::array<uint16_t, 6> neighbors{};
                    for (auto& n : neighbors)
                        n = Raw(ids[random() % std::size(ids)], random() % 16);
                    // Include valid paired doors, stairs and plants frequently.
                    if (pass % 4 == 0)
                        neighbors[4] = Raw(id, 8 + (random() % 8));
                    if (pass % 4 == 1)
                        neighbors[5] = Raw(id, random() % 8);
                    auto at = [&](int x, int y, int z) {
                        return neighbors[x < 0 ? 0 : x > 0 ? 1 : z < 0 ? 2 : z > 0 ? 3 : y > 0 ? 4 : 5];
                    };
                    const auto key = LegacyAppearanceKey(Raw(id, meta), at);
                    EXPECT_EQ(LegacyAppearance(key), LegacyAppearance(Raw(id, meta), at))
                        << "compact appearance exactly matches original resolver";
                    ++keyCases;
                }
}

TEST(Java189Parity, SnapshotReadsMatchTheLevel) {
    using namespace perlin::java;
    // Compare the compact appearance key with the original string resolver for
    // all contextual metadata and mixed neighborhoods, including invalid states.
    std::mt19937 random(0x189);
    // Exact read equivalence across section and column boundaries, including
    // negative coordinates and absent columns. A fresh reader is constructed
    // for each appearance update, after the raw blocks have been committed.
    Level readLevel;
    for (int cx = -1; cx <= 1; ++cx)
        for (int cz = -1; cz <= 1; ++cz) {
            if (cx == 1 && cz == 1)
                continue;
            readLevel.EnsureChunk(cx, cz);
            JavaChunkStates states;
            for (int sy = 0; sy < 2; ++sy) {
                auto cells = std::make_shared<JavaChunkStates::Section>();
                for (auto& cell : *cells)
                    cell = uint16_t(random() % 4096);
                states.sections[sy] = cells;
            }
            readLevel.SetJavaStates(cx, cz, std::move(states), 3, true);
        }
    JavaBlockSnapshotReader reader(readLevel);
    int readCases = 0;
    for (int x = -17; x <= 17; ++x)
        for (int z = -17; z <= 17; ++z)
            for (int y = -1; y <= 32; ++y) {
                EXPECT_EQ(reader.Get(x, y, z), readLevel.GetJavaBlock(x, y, z))
                    << "scoped snapshot read matches Level";
                ++readCases;
            }
    {
        uint64_t direct = 0, snapshot = 0;
        for (int n = 0; n < 100; ++n)
            for (int x = -1; x <= 16; ++x)
                for (int z = -1; z <= 16; ++z)
                    for (int y = 0; y < 16; ++y)
                        direct += readLevel.GetJavaBlock(x, y, z).value_or(0);
        for (int n = 0; n < 100; ++n) {
            JavaBlockSnapshotReader r(readLevel);
            for (int x = -1; x <= 16; ++x)
                for (int z = -1; z <= 16; ++z)
                    for (int y = 0; y < 16; ++y)
                        snapshot += r.Get(x, y, z).value_or(0);
        }
        EXPECT_EQ(direct, snapshot) << "benchmark checksum equality";
    }
}
