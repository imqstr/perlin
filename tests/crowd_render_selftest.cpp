#include "client/systems/entity/CrowdPose.hpp"
#include "client/systems/entity/NametagLayout.hpp"

#include <gtest/gtest.h>

using namespace perlin::entity;

TEST(CrowdRender, PoseSampleRate) {
    EXPECT_FALSE(SamePoseSample(1, 36, 0, 0.001));
    EXPECT_FALSE(SamePoseSample(1, 400, 1, 0));
    int builds = 0;
    for (int frame = 1; frame <= 600; ++frame) {
        int refresh = 0;
        for (int id = 1; id <= 100; ++id)
            refresh += !SamePoseSample(id, 400, (frame - 1) / 600.0, frame / 600.0);
        EXPECT_GE(refresh, 12);
        EXPECT_LE(refresh, 18);
        builds += refresh;
    }
    EXPECT_EQ(builds, 9000);
}

TEST(CrowdRender, PosesAreReusedUntilTheActorChanges) {
    struct Actor {
        uint64_t spawnSerial = 1, flags = 0, flagsExtended = 0;
        uint32_t swingSerial = 0, hurtSerial = 0;
        float scale = 1;
        std::string mainHand, offHand, armor[4];
    } actor;
    CrowdPose pose;
    EXPECT_FALSE(pose.Matches(actor, 0));
    EXPECT_FALSE(pose.CanCacheBody(actor));
    pose.Capture(actor, 0);
    EXPECT_TRUE(pose.CanCacheBody(actor));
    for (auto& item : actor.armor) {
        item = "minecraft:diamond_chestplate";
        EXPECT_FALSE(pose.CanCacheBody(actor));
        item = "minecraft:air";
        EXPECT_TRUE(pose.CanCacheBody(actor));
    }
    EXPECT_TRUE(pose.Matches(actor, 0));
    EXPECT_FALSE(pose.Matches(actor, 1));
    actor.mainHand = "minecraft:bow";
    EXPECT_FALSE(pose.Matches(actor, 0));
    pose.Capture(actor, 0);
    ++actor.swingSerial;
    EXPECT_FALSE(pose.Matches(actor, 0));
    pose.Capture(actor, 0);
    ++actor.spawnSerial;
    EXPECT_FALSE(pose.Matches(actor, 0));
}

TEST(CrowdRender, NametagLayout) {
    NametagLayout label;
    label.text = "Player";
    label.key = {1, 2, false, true, false};
    EXPECT_TRUE(label.Matches(label.key, "Player", ""));
    EXPECT_FALSE(label.Matches(label.key, "Player", "badge"));
    EXPECT_FALSE(label.Matches(label.key, "Updated", ""));
    EXPECT_FALSE(label.Matches({1, 3, false, true, false}, "Player", ""));
    EXPECT_FALSE(label.Matches({1, 2, false, true, true}, "Player", ""));
    EXPECT_EQ(NametagLayout::TextOpacity(false, false, false), 1.0f);
    EXPECT_EQ(NametagLayout::TextOpacity(false, false, true), 32.0f / 255.0f);
    EXPECT_EQ(NametagLayout::TextOpacity(true, true, false), 32.0f / 255.0f);
    EXPECT_EQ(NametagLayout::TextOpacity(true, false, false), 127.0f / 255.0f);
}
