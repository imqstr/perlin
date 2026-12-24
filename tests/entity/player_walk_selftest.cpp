#include "client/systems/entity/BedrockAnimation.hpp"
#include "../support/TestData.hpp"
#include "../support/VanillaPlayer.hpp"

#include <gtest/gtest.h>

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
            auto actual = bedrock::PlayerPose(context, 0, false);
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
                bedrock::WalkCycle walk;
                walk.Reset(0);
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
