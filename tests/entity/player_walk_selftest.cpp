#include "client/systems/entity/BedrockAnimation.hpp"
#include "../support/TestData.hpp"
#include "../support/VanillaPlayer.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

using namespace perlin::entity;

namespace {
    class PlayerWalk : public testing::Test {
    protected:
        void SetUp() override {
            const std::string pack = perlin::test::vanillaPack();
            if (pack.empty()) {
                GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
            }
            vanilla.emplace(pack);
            player.isPlayer = true;
            player.onGround = true;
            context.e = &player;
            context.headYaw = 25;
            context.pitch = -15;
        }

        void compare(const char* what) {
            const auto expected = vanilla->pose(context);
            auto actual = perlin::entity::bedrock::PlayerPose(context, 0, false);
            for (const char* bone :
                 {"root", "waist", "body", "head", "rightarm", "leftarm", "rightleg", "leftleg"}) {
                const auto found = expected.find(bone);
                const perlin::attachable::BoneXform want =
                    found == expected.end() ? perlin::attachable::BoneXform{} : found->second;
                const perlin::attachable::BoneXform& have = actual[bone];
                for (int axis = 0; axis < 3; ++axis) {
                    ASSERT_NEAR(have.rotation[axis], want.rotation[axis], 0.002f)
                        << what << ": rotation " << axis << " of " << bone << " at " << context.life;
                    ASSERT_NEAR(have.position[axis], want.position[axis], 0.0001f)
                        << what << ": position " << axis << " of " << bone << " at " << context.life;
                }
                ASSERT_EQ(have.entityRelativeRotation, want.entityRelativeRotation) << what << ": " << bone;
            }
        }

        std::optional<perlin::test::VanillaPlayer> vanilla;
        Entity player;
        QueryContext context;
    };
}

TEST_F(PlayerWalk, FollowsThePackThroughEveryGait) {
    const std::string empty, stick = "minecraft:stick";
    for (const uint64_t pose : {uint64_t{0}, uint64_t{flag::Sneaking}}) {
        for (const auto& [right, left] :
             {std::pair{empty, empty}, {stick, empty}, {empty, stick}, {stick, stick}}) {
            player.flags = pose;
            player.mainHand = right;
            player.offHand = left;
            for (const float step : {0.0f, 0.065f, 0.216f, 0.281f, 0.4f}) {
                perlin::entity::bedrock::WalkCycle walk;
                context.life = 0;
                // Four seconds of walking, then two of coming to rest.
                for (int tick = 0; tick < 120; ++tick) {
                    walk.Tick(player, tick < 80 ? step : 0, 0, false);
                    for (int frame = 0; frame < 12; ++frame) {
                        const auto sample = walk.Sample(static_cast<float>(frame) / 12);
                        context.limbSwing = sample.distance;
                        context.limbAmount = sample.speed;
                        context.life += 1.0f / 240;
                        compare(pose ? "sneaking" : "standing");
                        if (HasFatalFailure()) {
                            return;
                        }
                    }
                }
            }
        }
    }
}

TEST_F(PlayerWalk, HeadStopsAtTheShoulderLikeThePack) {
    for (int yaw = -180; yaw <= 180; yaw += 5) {
        player.flags = yaw % 2 ? flag::Sneaking : 0;
        context.headYaw = 170 + static_cast<float>(yaw);
        context.bodyYaw = 170;
        compare("turned head");
    }
}

TEST(PlayerGait, TurningOnTheSpotMovesTheLegs) {
    // A frame between two equal ticks does not give the same position back to the last bit.
    const double start = 100.3;
    Entity player;
    perlin::entity::bedrock::PlayerGait gait, still;
    gait.Reset({start, 64, -start}, 0);
    still = gait;
    double noisy = start;
    for (int tick = 1; tick <= 20; ++tick) {
        const float facing = static_cast<float>(tick) * 15;
        noisy = std::nextafter(start, tick % 2 ? 1000.0 : 0.0);
        gait.Tick(player, {noisy, 64, -start}, facing, false, false);
        still.Tick(player, {start, 64, -start}, facing, false, false);
        EXPECT_FLOAT_EQ(gait.Walk(1).speed, still.Walk(1).speed);
    }
    EXPECT_GT(gait.Walk(1).speed, 0.4f);
}

TEST(PlayerGait, TeleportsKeepNothing) {
    Entity player;
    perlin::entity::bedrock::PlayerGait gait;
    gait.Reset({0, 64, 0}, 0);
    for (int tick = 1; tick <= 10; ++tick) {
        gait.Tick(player, {0, 64, tick * 0.28}, 0, false, false);
    }
    EXPECT_GT(gait.Walk(1).speed, 0.9f);
    gait.Tick(player, {500, 64, 500}, 120, false, false);
    EXPECT_EQ(gait.Walk(1).speed, 0);
    EXPECT_EQ(gait.Walk(0).speed, 0);
    EXPECT_EQ(gait.BodyYaw(0), 120);
}

// Walks, turns, strafes, jumps and stops at 240 frames per second, with the ticks between two frames.
TEST(PlayerGait, StaysSmoothThroughEveryChange) {
    struct Part {
        glm::dvec3 step;
        float turn;
        bool jump, swing;
    };
    const std::array parts{
        Part{{0, 0, 0}, 0, false, false},        Part{{0, 0, 0.216}, 0, false, false},
        Part{{0, 0, 0.281}, 9, false, false},    Part{{0.216, 0, 0}, 0, false, false},
        Part{{-0.216, 0, 0}, 0, false, true},    Part{{0, 0, -0.216}, -20, false, false},
        Part{{0.1, 0.3, 0.262}, 0, true, false}, Part{{0.1, -0.3, 0.262}, 0, false, false},
        Part{{0, 0, 0}, 45, false, false},       Part{{0, 0, 0}, 0, false, false},
    };
    Entity player;
    player.isPlayer = true;
    QueryContext context;
    context.e = &player;
    perlin::entity::bedrock::PlayerGait gait;
    glm::dvec3 position{12.7, 64, -3.1};
    float facing = 150;
    gait.Reset(position, facing);
    std::optional<perlin::attachable::Pose> before;
    float bodyBefore = 0;
    for (int round = 0; round < 3; ++round) {
        for (const Part& part : parts) {
            player.jumpGait = part.jump;
            for (int tick = 0; tick < 7 + round * 6; ++tick) {
                position += part.step;
                facing += part.turn;
                gait.Tick(player, position, facing, part.swing, false);
                for (int frame = 0; frame < 12; ++frame) {
                    const float partial = static_cast<float>(frame) / 12;
                    const auto walk = gait.Walk(partial);
                    context.limbSwing = walk.distance;
                    context.limbAmount = walk.speed;
                    context.bodyYaw = gait.BodyYaw(partial);
                    context.headYaw = facing - part.turn * (1 - partial);
                    context.life += 1.0f / 240;
                    auto pose = perlin::entity::bedrock::PlayerPose(context, 0, false);
                    if (before) {
                        // The legs swing 80 degrees at most, 38 degrees of the wave per tick.
                        for (const char* bone : {"rightarm", "leftarm", "rightleg", "leftleg"}) {
                            const float moved = glm::length(pose[bone].rotation - (*before)[bone].rotation);
                            ASSERT_LT(moved, 6.5f) << bone;
                        }
                        ASSERT_LT(std::abs(std::remainder(context.bodyYaw - bodyBefore, 360.0f)), 5.0f);
                    }
                    before = std::move(pose);
                    bodyBefore = context.bodyYaw;
                }
            }
        }
    }
    EXPECT_LT(gait.Walk(1).speed, 0.05f) << "the legs come to rest";
}

TEST(TargetRotation, OnlyBedrockHeadsStopAtTheShoulder) {
    Entity actor;
    QueryContext context;
    context.e = &actor;
    context.headYaw = 120;
    perlin::molang::Value out;
    ASSERT_TRUE(EvalEntityQuery(context, "target_y_rotation", {}, out));
    EXPECT_EQ(out.n, 85);
    actor.javaEdition = true;
    ASSERT_TRUE(EvalEntityQuery(context, "target_y_rotation", {}, out));
    EXPECT_EQ(out.n, 120);
}
