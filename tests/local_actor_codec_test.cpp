#include "client/systems/actor/LocalActor.hpp"
#include <gtest/gtest.h>
#include <limits>
TEST(LocalActorCodec, RoundTrip) {
    using namespace perlin::entity;
    LocalActor a;
    a.type = "example:actor";
    a.nameTag = "Test";
    a.x = -42.25;
    a.y = 64;
    a.z = 19.5;
    a.variant = 3;
    a.scale = 2;
    a.headYaw = 35;
    a.variables["animation.speed"] = 1.25f;
    auto bytes = EncodeLocalActor(kLocalActorIdBase, false, a);
    uint64_t id = 0;
    bool removed = true;
    LocalActor b;
    EXPECT_TRUE(DecodeLocalActor(bytes, id, removed, b));
    EXPECT_EQ(id, kLocalActorIdBase);
    EXPECT_FALSE(removed);
    EXPECT_EQ(b.type, a.type);
    EXPECT_EQ(b.nameTag, a.nameTag);
    EXPECT_EQ(b.x, a.x);
    EXPECT_EQ(b.y, a.y);
    EXPECT_EQ(b.z, a.z);
    EXPECT_EQ(b.scale, a.scale);
    EXPECT_EQ(b.variant, a.variant);
    EXPECT_EQ(b.variables, a.variables);
    EXPECT_EQ(b.headYaw, a.headYaw);
    for (size_t i = 0; i < bytes.size(); ++i) {
        std::vector<uint8_t> truncated(bytes.begin(), bytes.begin() + i);
        EXPECT_FALSE(DecodeLocalActor(truncated, id, removed, b));
    }
    bytes.push_back(0);
    EXPECT_FALSE(DecodeLocalActor(bytes, id, removed, b));
    bytes = EncodeLocalActor(kLocalActorIdBase, true);
    EXPECT_TRUE(DecodeLocalActor(bytes, id, removed, b));
    EXPECT_TRUE(removed);
    EXPECT_FALSE(DecodeLocalActor(EncodeLocalActor(123, true), id, removed, b));
}

TEST(LocalActorCodec, RejectsBadActors) {
    using namespace perlin::entity;
    LocalActor a;
    a.type = "example:actor";
    a.nameTag = "Test";
    a.x = -42.25;
    a.y = 64;
    a.z = 19.5;
    a.variant = 3;
    a.scale = 2;
    a.headYaw = 35;
    a.variables["animation.speed"] = 1.25f;
    a.x = std::numeric_limits<double>::infinity();
    EXPECT_FALSE(ValidLocalActor(a));
    a.x = 0;
    a.variables["BAD!"] = 0;
    EXPECT_FALSE(ValidLocalActor(a));
}
