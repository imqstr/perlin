#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/entity/AnimationRules.hpp"
#include "client/systems/entity/AnimationSet.hpp"

#include <gtest/gtest.h>

using perlin::PlayerModel;
namespace anim = perlin::anim;
using namespace perlin::entity;
using java::ArmPose;

namespace {

    Entity player(const char* mainHand, const char* offHand, bool java) {
        Entity e;
        e.isPlayer = true;
        e.javaEdition = java;
        e.mainHand = mainHand;
        e.offHand = offHand;
        return e;
    }

    AnimationSet set(PlayerModel model, bool bedrockAnimations = false, bool offhandParity = false) {
        return ChooseAnimations(model, bedrockAnimations, offhandParity);
    }

    QueryContext resolve(const AnimationRules& rules, const Entity& e, bool ownOffhand = false) {
        QueryContext c;
        c.e = &e;
        c.using_ = e.Has(flag::UsingItem);
        c.useOffhand = e.isSelf ? ownOffhand : rules.remoteUsesOffhand(e);
        c.blocking = rules.blocking(c);
        return c;
    }

    TEST(AnimationSet, Looks) {
        EXPECT_EQ(set(PlayerModel::Bedrock).thirdPerson, PlayerLook::Java)
            << "players look like Java by default";
        EXPECT_EQ(set(PlayerModel::Java189, true).thirdPerson, PlayerLook::Bedrock)
            << "the option selects the Bedrock look in every session";
        anim::gThirdPersonStyle = 2;
        EXPECT_EQ(set(PlayerModel::Bedrock).thirdPerson, PlayerLook::BedrockPosesOnly)
            << "a plugin selects the poses of one view and leaves the rig to the pack";
        EXPECT_EQ(set(PlayerModel::Bedrock).firstPerson, PlayerLook::Java);
        anim::gThirdPersonStyle = 1;
        EXPECT_EQ(set(PlayerModel::Bedrock, true).thirdPerson, PlayerLook::Java)
            << "a plugin can keep the Java look over the option";
        anim::gThirdPersonStyle = 0;
    }

    TEST(AnimationSet, SwordBlock) {
        Entity e = player("minecraft:diamond_sword", "", true);
        e.SetFlag(flag::UsingItem);
        const auto& java189 = set(PlayerModel::Java189).For(e);
        const auto& java1122 = set(PlayerModel::Java1122).For(e);
        EXPECT_EQ(java189.armPose(resolve(java189, e), false), ArmPose::Block) << "1.8.9 blocks with a sword";
        EXPECT_EQ(java1122.armPose(resolve(java1122, e), false), ArmPose::Item)
            << "1.12.2 no longer blocks with a sword";
        EXPECT_EQ(java189.armPose(resolve(java189, e), true), ArmPose::Empty) << "1.8.9 has no off hand";
        EXPECT_FALSE(java189.leftHandedPlayers) << "1.8.9 players are right-handed";
        EXPECT_TRUE(java1122.leftHandedPlayers);
    }

    TEST(AnimationSet, ActiveHand) {
        Entity e = player("minecraft:apple", "minecraft:shield", true);
        e.SetFlag(flag::UsingItem);
        for (const auto model : {PlayerModel::Java1122, PlayerModel::Java1201}) {
            const auto& rules = set(model).For(e);
            e.props.Set("java_active_hand", 0);
            EXPECT_FALSE(rules.blocking(resolve(rules, e)))
                << "eating does not raise the shield of the other hand";
            EXPECT_EQ(rules.armPose(resolve(rules, e), true), ArmPose::Item) << "the idle shield stays down";
            e.props.Set("java_active_hand", 1);
            EXPECT_TRUE(rules.blocking(resolve(rules, e))) << "a shield blocks from the off hand";
            EXPECT_EQ(rules.armPose(resolve(rules, e), true), ArmPose::Block) << "the shield arm is raised";
        }
        e = player("minecraft:trident", "", true);
        e.SetFlag(flag::UsingItem);
        const auto& java1122 = set(PlayerModel::Java1122).For(e);
        const auto& java1201 = set(PlayerModel::Java1201).For(e);
        EXPECT_EQ(java1122.armPose(resolve(java1122, e), false), ArmPose::Item)
            << "only 1.20.1 knows how to throw a trident";
        EXPECT_EQ(java1201.armPose(resolve(java1201, e), false), ArmPose::Trident);
    }

    TEST(AnimationSet, BedrockShield) {
        Entity e = player("", "minecraft:shield", false);
        e.isSelf = true;
        e.SetFlag(flag::Sneaking);
        const auto& oneHand = set(PlayerModel::Bedrock).For(e);
        const auto& twoHands = set(PlayerModel::Bedrock, false, true).For(e);
        EXPECT_EQ(oneHand.armPose(resolve(oneHand, e), true), ArmPose::Block) << "sneaking raises a shield";
        EXPECT_EQ(twoHands.armPose(resolve(twoHands, e), true), ArmPose::Item)
            << "sneaking does not raise a shield that has to be used";
        e.SetFlag(flag::UsingItem);
        EXPECT_EQ(twoHands.armPose(resolve(twoHands, e, true), true), ArmPose::Block)
            << "using the off hand raises its shield";
    }

    TEST(AnimationSet, OffhandBow) {
        Entity e = player("", "minecraft:bow", false);
        e.isSelf = true;
        e.SetFlag(flag::UsingItem);
        const auto& rules = set(PlayerModel::Bedrock, false, true).For(e);
        const auto pose = JavaLookPose(rules, resolve(rules, e, true), 0, 0, false);
        EXPECT_LT(pose.rightArm.rotation.y, -0.4f) << "a bow in the off hand is drawn from the left";
        EXPECT_LT(pose.leftArm.rotation.y, 0.2f);
    }

    TEST(AnimationSet, BedrockLookForJavaPlayers) {
        Entity e = player("minecraft:shield", "", true);
        e.SetFlag(flag::Sneaking);
        const auto& rules = set(PlayerModel::Java1201, true).For(e);
        QueryContext c = resolve(rules, e);
        const auto idle = rules.bedrockPose(c, 0, false, false, nullptr, {}).at("rightarm").rotation;
        c.blocking = true;
        const auto raised = rules.bedrockPose(c, 0, false, false, nullptr, {}).at("rightarm").rotation;
        EXPECT_LT(raised.y, idle.y) << "sneaking alone does not raise the shield of a Java player";
    }

    TEST(AnimationSet, UseTicksBelongToTheItemThatWasUsed) {
        const Entity e = player("minecraft:trident", "", false);
        const auto& rules = set(PlayerModel::Bedrock, true).For(e);
        const OwnItemUse drawingBow{
            .rangedTicks = 9, .consumeTicks = 9, .scoping = true, .item = "minecraft:bow"};
        EXPECT_EQ(rules.ownUseTicks("minecraft:bow", drawingBow), 9);
        for (const char* next : {"minecraft:trident", "minecraft:apple", "minecraft:spyglass"}) {
            const auto ticks = rules.ownUseTicks(next, drawingBow);
            ASSERT_TRUE(ticks);
            EXPECT_LT(*ticks, 0) << next << " is not raised for the rest of the tick after a slot change";
        }
        EXPECT_FALSE(rules.ownUseTicks("minecraft:stick", drawingBow));
    }

    TEST(AnimationSet, Projectiles) {
        std::optional<glm::vec2> angles;
        Entity e;
        e.flightKnown = true;
        e.prevFlightAngles = {10, 0};
        e.flightAngles = {20, 10};
        set(PlayerModel::Bedrock).For(e).aimProjectile(e, 0.5f, angles);
        EXPECT_EQ(angles, glm::vec2(15, 5)) << "a Bedrock projectile turns between its flight angles";

        e = {};
        e.javaEdition = true;
        e.vel = {0, 0, 1};
        angles.reset();
        const auto& java = set(PlayerModel::Java189).For(e);
        java.aimProjectile(e, 0.5f, angles);
        ASSERT_TRUE(angles) << "a Java projectile points along its motion";
        EXPECT_EQ(angles->x, 0);
        EXPECT_EQ(angles->y, 0);
        e.vel = {1, 0, 0};
        e.arrowStopped = true;
        java.aimProjectile(e, 0.5f, angles);
        ASSERT_TRUE(angles) << "a stuck Java arrow keeps its heading";
        EXPECT_EQ(angles->x, 0);
    }
}
