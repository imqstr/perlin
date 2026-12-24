#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/actor/EntityScale.hpp"
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/camera/CameraEffects.hpp"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <chrono>
#include <cstdlib>
#include <optional>

using namespace perlin::entity;

namespace {

    bool Close(float a, float b) {
        return std::abs(a - b) < 0.0001f;
    }
}

class BedrockAnimationTest : public testing::Test {
protected:
    BedrockAnimationTest() {
        player.isPlayer = true;
        c.e = &player;
        c.bodyYaw = 175;
        c.headYaw = -175;
        c.limbAmount = 1;
    }

    Entity player;
    QueryContext c;
    auto pose(float attack = 0, bool left = false) {
        return bedrock::PlayerPose(c, attack, left);
    }
};

TEST_F(BedrockAnimationTest, PluginsOverrideTheStyle) {
    EXPECT_TRUE(bedrock::UsePlayerPose(true, false, true))
        << "standard Bedrock player skips pack controllers";
    EXPECT_TRUE(bedrock::UsePlayerPose(false, false, true))
        << "the toggle also bypasses pack controllers for custom rigs";
    EXPECT_FALSE(bedrock::UsePlayerPose(true, false, false)) << "Java remains the default";
    perlin::anim::gThirdPersonStyle.store(2);
    EXPECT_TRUE(bedrock::UsePlayerPose(true, false, false))
        << "the plugin override alone keeps the existing custom rig behavior";
    EXPECT_FALSE(bedrock::UsePlayerPose(false, false, false));
    perlin::anim::gThirdPersonStyle.store(0);
    perlin::anim::gFirstPersonStyle.store(1);
    EXPECT_FALSE(bedrock::UsePlayerPose(true, true, true))
        << "first-person override leaves third person alone";
    EXPECT_TRUE(bedrock::UsePlayerPose(true, false, true));
    perlin::anim::gFirstPersonStyle.store(0);
}

TEST_F(BedrockAnimationTest, ArmorFollowsNamedAttachments) {
    using namespace perlin::attachable;
    for (int count : {0, 6, 16, 48}) {
        Geometry rig, layer;
        Pose pose;
        for (int i = 0; i < count; ++i) {
            Bone& b = rig.bones.emplace_back();
            b.name = i == 0 || i == 15 ? "root" : i % 5 == 0 ? "arm" : "joint" + std::to_string(i);
            b.pivot = {float(i), 4.5f, 0.25f};
            b.parent = i - 1;
            b.rotation = {0, float(i - 3), 0};
            auto& x = pose[b.name];
            x.position = {0, 0.125f, 0};
            x.rotation = {float(i), 0, 0};
            x.scale = {1.01f, 0.99f, 1};
            x.entityRelativeRotation = (i % 7) == 2;
        }
        for (auto name : {"root", "arm", "joint2", "trim"}) {
            Bone& b = layer.bones.emplace_back();
            b.name = name;
            b.parent = int(layer.bones.size()) - 2;
            b.cubes.emplace_back();
        }
        glm::mat4 root(1);
        glm::vec3 pivot(0);
        bool hasRoot = BoneWorld(rig, pose, "root", root, pivot);
        BoneWorlds byName;
        ComputeBoneWorlds(rig, pose, byName);
        std::vector<glm::mat4> matrices, actual, expected;
        ComputeBoneMatrices(rig, pose, nullptr, nullptr, matrices);
        WornPose captured, fallback;
        captured.Capture(rig, matrices);
        MaskSkinBones(rig, {}, matrices);
        fallback.Ensure(rig, pose);
        for (bool wings : {false, true}) {
            SkinBones(layer, pose, {}, hasRoot ? &root : nullptr, wings ? nullptr : &byName, expected);
            for (const auto* worn : {&captured, &fallback}) {
                worn->Skin(layer, pose, wings ? WornPose::Fit::None : WornPose::Fit::Bones, actual);
                EXPECT_EQ(actual, expected) << "unmasked armor transforms match named attachments and elytra";
            }
        }
    }
}

TEST(BedrockArmor, SitsOnTheJointsOfTheBody) {
    using namespace perlin::attachable;
    Geometry slim, armor;
    Bone& arm = slim.bones.emplace_back();
    arm.name = "leftarm";
    arm.pivot = {5, 21.5f, 0};
    Bone& sleeve = armor.bones.emplace_back();
    sleeve.name = "leftarm";
    sleeve.pivot = {5, 22, 0};
    sleeve.cubes.emplace_back();
    Pose pose, offsets;
    for (int frame = 0; frame < 240; ++frame) {
        pose["leftarm"].rotation = {frame * 1.5f, frame * 0.5f, 10};
        pose["leftarm"].position = {0, frame * 0.01f, 0};
        offsets["leftarm"].position = {0, 0, 0.25f};
        std::vector<glm::mat4> body, worn;
        ComputeBoneMatrices(slim, pose, nullptr, nullptr, body);
        WornPose attached;
        attached.Capture(slim, body);
        attached.Skin(armor, {}, WornPose::Fit::Joints, worn);
        const auto at = [](const glm::mat4& m, glm::vec3 p) {
            return glm::vec3(m * glm::vec4(p, 1));
        };
        EXPECT_LT(glm::distance(at(worn[0], {5, 22, 0}), at(body[0], {5, 21.5f, 0})), 1e-4f);
        EXPECT_LT(glm::distance(at(worn[0], {8, 12, 2}), at(body[0], {8, 11.5f, 2})), 1e-4f);
        attached.Skin(armor, offsets, WornPose::Fit::Joints, worn);
        EXPECT_LT(glm::distance(at(worn[0], {5, 22, 0}), at(body[0], {5, 21.5f, 0.25f})), 1e-4f);
    }
}

TEST(BedrockArmor, SkinsMoveTheirArmorWithLocators) {
    using namespace perlin::attachable;
    GeometryLibrary library;
    library.Load(R"({"format_version": "1.12.0", "minecraft:geometry": [{
        "description": {"identifier": "geometry.small"},
        "bones": [{"name": "head", "pivot": [0, 20, 0],
                   "locators": {"armor_offset.helmet": [0, 21, 0.5], "lead": [0, 30, 0]}}]}]})");
    const Geometry* child = library.Find("geometry.small");
    ASSERT_TRUE(child);
    EXPECT_EQ(child->locators.at("armor_offset.helmet"), glm::vec3(0, 1, 0.5f));
    EXPECT_EQ(child->locators.at("lead"), glm::vec3(0, 30, 0));

    // The short legs of a character: boots are cut for legs of 12 pixels and must still stand on the floor.
    library.Load(R"({"format_version": "1.12.0", "minecraft:geometry": [{
        "description": {"identifier": "geometry.small_left_leg"},
        "bones": [{"name": "leftLeg", "pivot": [1.9, 11, 0],
                   "locators": {"armor_offset.left_boot": [1.9, 12, 0]}}]}]})");
    const Geometry* leg = library.Find("geometry.small_left_leg");
    ASSERT_TRUE(leg);
    Geometry boots;
    Bone& boot = boots.bones.emplace_back();
    boot.name = "leftleg";
    boot.pivot = {1.9f, 12, 0};
    boot.cubes.emplace_back();
    Pose offsets;
    offsets["leftleg"].position = leg->locators.at("armor_offset.left_boot");
    WornPose body;
    body.Ensure(*leg, {});
    std::vector<glm::mat4> worn;
    body.Skin(boots, offsets, WornPose::Fit::Joints, worn);
    EXPECT_NEAR((worn[0] * glm::vec4(1.9f, 0, 0, 1)).y, 0, 1e-5f);
}

TEST_F(BedrockAnimationTest, HeldItemUseFollowsTheActiveHand) {
    Entity itemUser;
    itemUser.mainHand = "minecraft:stick";
    for (const char* item :
         {"minecraft:bow", "minecraft:crossbow", "minecraft:trident", "minecraft:spyglass",
          "minecraft:goat_horn", "minecraft:brush", "minecraft:apple", "minecraft:diamond_spear"}) {
        itemUser.offHand = item;
        EXPECT_TRUE(bedrock::RemoteUseOffhand(itemUser))
            << "remote held-item poses can use the offhand with Bedrock offhand parity";
    }
    itemUser.mainHand = "minecraft:bow";
    EXPECT_FALSE(bedrock::RemoteUseOffhand(itemUser)) << "an active main-hand item takes precedence";
    const bedrock::HeldItemUse remoteUse{7.5f, true};
    EXPECT_EQ(remoteUse.TicksFor(false), 7.5f)
        << "held-item rendering uses the pose's fractional ticks only for the active hand";
    EXPECT_LT(remoteUse.TicksFor(true), 0);
    EXPECT_LT(bedrock::HeldItemUse{}.TicksFor(true), 0);
}

TEST_F(BedrockAnimationTest, RenderScopeFollowsTheLiveView) {
    Entity renderPlayer;
    renderPlayer.molangVariables.Set("map_face_icon", 1);
    renderPlayer.molangVariables.Set("is_first_person", 0);
    renderPlayer.molangVariables.Set("pack_state", 1);
    renderPlayer.mainHand = "minecraft:filled_map";
    renderPlayer.offHand = "minecraft:air";
    QueryContext view;
    view.e = &renderPlayer;
    view.firstPerson = true;
    auto render = bedrock::PlayerRenderScope(view, 0.25f, false);
    EXPECT_EQ(render.NumberVariable("is_first_person"), 1)
        << "native rendering starts with live view variables and ignores the entity's Molang overrides";
    EXPECT_EQ(render.NumberVariable("is_paperdoll"), 0);
    EXPECT_EQ(render.NumberVariable("attack_time"), 0.25);
    EXPECT_EQ(render.NumberVariable("map_face_icon"), 0);
    EXPECT_EQ(render.NumberVariable("pack_state"), 0);
    EXPECT_EQ(render.NumberVariable("two_handed_map"), 1)
        << "the native render scope shows the appropriate hands and head layer";
    EXPECT_EQ(render.NumberVariable("helmet_layer_visible"), 1);
    {
        using namespace perlin::molang;
        auto expression = Expr::Parse("v.attack_time + v.particle_age + v.two_handed_map");
        ASSERT_TRUE(expression) << "compiled native defaults";
        EXPECT_EQ(expression->Number(render), 1.25);
        render.variables["attack_time"] = Value::Num(4);
        EXPECT_EQ(expression->Number(render), 5) << "pack writes override the native defaults";
        EXPECT_EQ(render.ReadVariable("attack_time").n, 4);
        VariableTable base{{"attack_time", Value::Num(7)}, {"particle_age", Value::Num(2)}};
        Scope particle;
        particle.parent = &base;
        EXPECT_EQ(expression->Number(particle), 9)
            << "particle scopes read emitter variables through the parent table";
    }
    renderPlayer.offHand = "minecraft:photo_item";
    renderPlayer.armor[0] = "minecraft:iron_helmet";
    view.using_ = true;
    view.usedTicks = 5;
    view.maxUseTicks = 20;
    render = bedrock::PlayerRenderScope(view, 0, true);
    EXPECT_EQ(render.NumberVariable("is_paperdoll"), 1)
        << "the native render scope follows current equipment and use progress";
    EXPECT_EQ(render.NumberVariable("offhand_map_or_photo"), 1);
    EXPECT_EQ(render.NumberVariable("two_handed_map"), 0);
    EXPECT_EQ(render.NumberVariable("helmet_layer_visible"), 0);
    EXPECT_EQ(render.NumberVariable("item_use_normalized"), 0.75);
    view.useOffhand = true;
    EXPECT_EQ(bedrock::PlayerRenderScope(view, 0, false).NumberVariable("item_use_normalized"), 0)
        << "offhand use does not raise the main-hand render progress";
}

TEST_F(BedrockAnimationTest, CapeLiftsWithItsLag) {
    EXPECT_NEAR(bedrock::CapeFlapAmount({}, 0), 6.0f / 126, 0.0001f) << "an idle cape keeps its resting tilt";
    EXPECT_NEAR(bedrock::CapeFlapAmount({0, 0, -0.5f}, 0), 31.0f / 126, 0.0001f)
        << "the cape lifts when its lag trails behind the body";
    EXPECT_NEAR(bedrock::CapeFlapAmount({0, 0, -0.5f}, 180), 6.0f / 126, 0.0001f);
    EXPECT_NEAR(bedrock::CapeFlapAmount({-0.5f, 0, 0}, 0), 6.0f / 126, 0.0001f);
    EXPECT_NEAR(bedrock::CapeFlapAmount({0.4f, 0, -0.4f}, 45), 46.0f / 126, 0.0001f)
        << "diagonal cape lag uses both horizontal axes";
    EXPECT_EQ(bedrock::CapeFlapAmount({0, -1, 0}, 0), 0)
        << "vertical cape lift and the horizontal and combined caps follow Bedrock";
    EXPECT_NEAR(bedrock::CapeFlapAmount({0, 0.25f, 0}, 0), 16.0f / 126, 0.0001f);
    EXPECT_NEAR(bedrock::CapeFlapAmount({0, 0, -8}, 0), 96.0f / 126, 0.0001f);
    EXPECT_EQ(bedrock::CapeFlapAmount({0, 2, -8}, 0), 1);
}

TEST_F(BedrockAnimationTest, GlidingRotation) {
    EXPECT_NEAR(bedrock::GlidingRotation(0.25f, 30, 0, {0, 1}).pitch, -30, 0.0001f)
        << "Bedrock flight pitch eases in for ten ticks and then follows the player's aim";
    EXPECT_NEAR(bedrock::GlidingRotation(0.5f, 30, 0, {0, 1}).pitch, -120, 0.0001f);
    EXPECT_NEAR(bedrock::GlidingRotation(1, -30, 0, {0, 1}).pitch, -60, 0.0001f);
    EXPECT_EQ(bedrock::GlidingRotation(1, 0, 0, {0.06f, 1}).bank, 0)
        << "flight banks towards the travel direction after the sideways velocity threshold";
    EXPECT_NEAR(bedrock::GlidingRotation(1, 0, 0, {1, 1}).bank, 45, 0.0001f);
    EXPECT_NEAR(bedrock::GlidingRotation(1, 0, 0, {-1, 1}).bank, -45, 0.0001f);
    const float steepBank = glm::degrees(std::acos(std::cos(glm::radians(60.0f)) / std::sqrt(2.0f)));
    EXPECT_NEAR(bedrock::GlidingRotation(1, 60, 0, {1, 1}).bank, steepBank, 0.01f)
        << "flight bank uses both the yaw and the horizontal projection of the player's look";
    EXPECT_NEAR(bedrock::GlidingRotation(1, 0, 90, {-1, 1}).bank, 45, 0.0001f);
}

TEST_F(BedrockAnimationTest, ElytraUnfold) {
    Entity flyer;
    QueryContext flightView;
    flightView.e = &flyer;
    bedrock::ElytraAnimation wings;
    const auto sampleWings = [&](double time, glm::vec2 speed = {1, 0}) {
        flightView.now = time;
        return wings.Sample(flightView, speed);
    };
    const auto restedWing = sampleWings(1);
    flyer.SetFlag(flag::Gliding);
    const auto liftWing = sampleWings(1.05);
    const auto halfwayWing = sampleWings(1.10);
    const auto openWing = sampleWings(1.15);
    EXPECT_EQ(liftWing.position, restedWing.position)
        << "elytra unfold with the Bedrock hundred-millisecond transition";
    EXPECT_NEAR(halfwayWing.position.x, 3.25f, 0.0001f);
    EXPECT_NEAR(halfwayWing.rotation.z, -51.5f, 0.0001f);
    EXPECT_NEAR(openWing.rotation.z, -90, 0.0001f);
    EXPECT_NEAR(sampleWings(1.16, {0, -1}).rotation.z, -15, 0.0001f) << "elytra narrow in a vertical dive";
    flyer.SetFlag(flag::Swimming);
    flightView.swimAmount = 0.5f;
    const auto interruptedWing = sampleWings(1.17);
    flyer.flags &= ~flag::Gliding;
    const auto swimWing = sampleWings(1.27);
    EXPECT_NEAR(interruptedWing.rotation.z, -15, 0.0001f)
        << "elytra blend from their current angle when swimming interrupts a glide";
    EXPECT_NEAR(swimWing.rotation.x, 7.5f, 0.0001f);
    EXPECT_NEAR(swimWing.position.x, 5, 0.0001f);
    const auto sleepingWing = bedrock::ElytraWingPose(bedrock::ElytraMode::Sleeping, {}, 0);
    EXPECT_EQ(sleepingWing.position, glm::vec3(5, 4, -2))
        << "a sleeping player's elytra lie flat against the back";
    EXPECT_EQ(sleepingWing.rotation, glm::vec3(0, 0, -15));
}

TEST_F(BedrockAnimationTest, WalkStepScale) {
    EXPECT_NEAR(bedrock::WalkStep(2, true, false) * bedrock::kWalkDistanceScale, 1.2f, 0.0001f)
        << "grounded distance";
}

TEST_F(BedrockAnimationTest, TorsoTurnsWithTheHeadAndTheMovement) {
    Entity walker;
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, 45, {0, 0}, false), 0, 0.0001f)
        << "the Bedrock torso turns only when a stationary player looks past 50 degrees";
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, 60, {0, 0}, false), 7.5f, 0.0001f);
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, -130, {0, 0}, false), -73.75f, 0.0001f);
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, 0, {-0.03f, 0}, false), 0, 0.0001f)
        << "movement drives the torso into a strafe or backstep once it exceeds the step threshold";
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, 0, {-0.2f, 0}, false), 27, 0.0001f);
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, 0, {0, -0.2f}, false), -51, 0.0001f);
    EXPECT_NEAR(bedrock::PlayerBodyYaw(0, 40, {-0.2f, 0}, true), 12, 0.0001f)
        << "an attack turns the torso toward the actor's look direction across the yaw boundary";
    EXPECT_NEAR(bedrock::PlayerBodyYaw(179, -175, {0, 0}, true), -179.2f, 0.0001f);
}

TEST_F(BedrockAnimationTest, WalkCycleSpeed) {
    Entity walker;
    bedrock::WalkCycle gait;
    gait.Tick(walker, 0, bedrock::PlayerBodyYaw(0, 55, {0, 0}, false), false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.075f, 0.0001f)
        << "turning in place uses the Bedrock torso's actual turn";
    gait.Reset(0);
    gait.Tick(walker, 0.1f, 90, false);
    EXPECT_NEAR(gait.Sample(0).distance, 0, 0.0001f)
        << "walk speed and phase interpolate between Bedrock ticks and ignore turn while moving";
    EXPECT_NEAR(gait.Sample(0.5f).distance, 0.08f, 0.0001f);
    EXPECT_NEAR(gait.Sample(0.5f).speed, 0.08f, 0.0001f);
    EXPECT_NEAR(gait.Sample(1).speed, 0.16f, 0.0001f);
    gait.Tick(walker, 0.3f, 0, false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.496f, 0.0001f)
        << "faster travel caps the input to the walk cycle at 0.4 per tick";
    EXPECT_NEAR(gait.Sample(1).distance, 0.656f, 0.0001f);
    gait.Tick(walker, 0, -6, false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.4176f, 0.0001f)
        << "turning in place adds a limb step even when not moving";
    gait.Tick(walker, 0, 0, false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.25056f, 0.0001f) << "walking momentum fades when the player stops";
}

TEST_F(BedrockAnimationTest, WalkCycleWhileJumpingAndRiding) {
    Entity walker;
    bedrock::WalkCycle gait;

    gait.Reset(0);
    walker.onGround = false;
    walker.jumpGait = true;
    walker.jumpSerial = 1;
    gait.Reset(walker.jumpSerial);
    gait.Tick(walker, 0.3f, 0, false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.14f, 0.0001f)
        << "reopening the view mid-jump preserves the airborne gait";
    for (int jump = 0; jump < 3; ++jump) {
        walker.onGround = true;
        gait.Tick(walker, 0.3f, 0, false);
        const auto landing = gait.Sample(1);
        walker.onGround = false;
        gait.Tick(walker, 0.3f, 0, false);
        EXPECT_NEAR(gait.Sample(0).speed, landing.speed, 0.0001f)
            << "chained sprint jumps interpolate from landing without restarting the stride";
        EXPECT_NEAR(gait.Sample(0).distance, landing.distance, 0.0001f);
        EXPECT_NEAR(gait.Sample(1).speed, landing.speed * 0.6f + 0.14f, 0.0001f);
    }
    walker.jumpGait = false;
    walker.onGround = true;
    gait.Reset(0);
    gait.Tick(walker, 0.1f, 0, false);
    walker.onGround = false;
    gait.Tick(walker, 0.2f, 0, false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.208f, 0.0001f)
        << "a pending jump reduces the gait input once airborne";
    walker.onGround = true;
    gait.Tick(walker, 0.2f, 0, false);
    EXPECT_NEAR(gait.Sample(1).speed, 0.4448f, 0.0001f) << "landing restores the grounded gait input";
    walker.SetFlag(flag::Onfire);
    gait.Tick(walker, 0.2f, 0, true);
    EXPECT_NEAR(gait.Sample(1).speed, 0.74688f, 0.0001f) << "fire and damage share the same gait boost";
    const float finalStep = gait.Sample(1).distance;
    walker.vehicleUid = 12;
    gait.Tick(walker, 0.2f, 90, false);
    EXPECT_NEAR(gait.Sample(1).distance, finalStep, 0.0001f)
        << "a passenger holds its walk phase while the vehicle moves";
    EXPECT_NEAR(gait.Sample(0.5f).speed, 0, 0.0001f);
    EXPECT_EQ(bedrock::WalkStep(2, false, false), 0)
        << "air travel, sneaking and teleports do not advance the walk phase";
    EXPECT_EQ(bedrock::WalkStep(2, true, true), 0);
    EXPECT_EQ(bedrock::WalkStep(9, true, false), 0);
}

TEST_F(BedrockAnimationTest, SleepingPose) {
    Entity sleeper;
    sleeper.sleeping = true;
    QueryContext sleepingView;
    sleepingView.e = &sleeper;
    const glm::vec3 bedDirections[] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}};
    for (int dir = 0; dir < 4; ++dir) {
        sleeper.bedDirection = dir;
        for (const float yaw : {0.0f, 73.0f}) {
            sleepingView.bodyYaw = yaw;
            const auto pose = bedrock::PlayerPose(sleepingView, 0, false);
            const auto& root = pose.at("root");
            auto world = glm::rotate(glm::mat4(1), glm::radians(-yaw), glm::vec3(0, 1, 0));
            world = glm::scale(world, glm::vec3(1, 1, -1));
            world = glm::translate(world, root.position) * perlin::attachable::EulerZYX(root.rotation);
            const auto neck = world * glm::vec4(0, 24, 0, 1);
            const auto feet = world * glm::vec4(0, 0, 0, 1);
            EXPECT_LT(glm::length(glm::vec3(neck)), 0.0001f)
                << "sleeping keeps the neck over the head of the bed as the body faces each cardinal direction";
            EXPECT_LT(glm::length(glm::vec3(feet) + bedDirections[dir] * 24.0f), 0.0001f);
            EXPECT_EQ(pose.at("head").rotation, glm::vec3(30, 0, 0))
                << "the sleeping head tilt uses the bed pose instead of the look direction";
        }
    }
    const auto anchor = bedrock::SleepingAnchor({-2, 64, 5}, false);
    const auto straw = bedrock::SleepingAnchor({-2, 64, 5}, true);
    EXPECT_EQ(anchor.x, -1.5) << "bed and straw bed use their native sleeping heights above the block";
    EXPECT_EQ(anchor.z, 5.5);
    EXPECT_NEAR(static_cast<float>(anchor.y - 64), 0.7140625f, 0.0001f);
    EXPECT_NEAR(static_cast<float>(anchor.y - straw.y), 5.0f / 16, 0.0001f);
    EXPECT_FALSE(bedrock::JavaPlayerPose(sleepingView, 0, false).contains("root"))
        << "Java actors retain their existing sleeping pose";
    sleeper.bedDirection = -1;
    EXPECT_FALSE(bedrock::PlayerPose(sleepingView, 0, false).contains("root"))
        << "the Bedrock sleep transform requires direction data from the native view";
}

TEST_F(BedrockAnimationTest, SleepingCamera) {
    const glm::vec3 bedDirections[] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}};

    const glm::ivec3 testBed{2, 64, -3};
    const auto enterBed = bedrock::SleepingCamera(testBed, 0, false, 0);
    const auto halfway = bedrock::SleepingCamera(testBed, 0, false, 2.5f);
    const auto restingCamera = bedrock::SleepingCamera(testBed, 0, false, 5);
    EXPECT_NEAR(enterBed.pitch, 40, 0.0001f) << "the sleep camera levels out over five seconds";
    EXPECT_NEAR(halfway.pitch, 20, 0.0001f);
    EXPECT_NEAR(restingCamera.pitch, 0, 0.0001f);
    EXPECT_NEAR(bedrock::SleepingCamera(testBed, 0, false, 1.25f).pitch, 37.5f, 0.0001f)
        << "the sleep camera uses cubic easing in both halves";
    EXPECT_NEAR(bedrock::SleepingCamera(testBed, 0, false, 3.75f).pitch, 2.5f, 0.0001f);
    for (int dir = 0; dir < 4; ++dir) {
        const auto sleepingCamera = bedrock::SleepingCamera(testBed, dir, false, 10);
        const glm::vec3 expected =
            glm::vec3(testBed) + glm::vec3(0.5f, 0.90625f + 0.65f, 0.5f) + bedDirections[dir] * 0.8f;
        const float yaw = glm::radians(sleepingCamera.yaw);
        EXPECT_LT(glm::length(sleepingCamera.position - expected), 0.0001f)
            << "the sleeping view settles beyond the pillow and faces the bed in all four directions";
        EXPECT_LT(glm::length(glm::vec3(std::cos(yaw), 0, std::sin(yaw)) + bedDirections[dir]), 0.0001f);
    }
    EXPECT_NEAR(restingCamera.position.y - bedrock::SleepingCamera(testBed, 0, true, 5).position.y, 5.0f / 16,
                0.0001f)
        << "the straw bed lowers the camera by the same height difference as the model";
    EXPECT_EQ(bedrock::SleepingFade(0), 0)
        << "the sleep tint fades in for five seconds and clears in half a second";
    EXPECT_NEAR(bedrock::SleepingFade(2.5f), 0.4315f, 0.0001f);
    EXPECT_NEAR(bedrock::SleepingFade(5), 0.863f, 0.0001f);
    EXPECT_NEAR(bedrock::SleepingFade(5.25f), 0.4315f, 0.0001f);
    EXPECT_EQ(bedrock::SleepingFade(5.5f), 0);
}

TEST_F(BedrockAnimationTest, CameraBob) {
    EXPECT_NEAR(bedrock::CameraBobAmount(0, 0.3f, true), 0.008f, 0.0001f) << "camera bob caps step speed";
    EXPECT_NEAR(bedrock::CameraBobAmount(0, 0.05f, true), 0.004f, 0.0001f)
        << "camera bob uses low step speed";
    EXPECT_NEAR(bedrock::CameraBobAmount(0.1f, 0.3f, false), 0.092f, 0.0001f)
        << "camera bob decays in the air";
    EXPECT_EQ(bedrock::CameraBob(0.5f, 0, 25), glm::mat4(1)) << "stationary camera has no walk transform";
    EXPECT_NEAR(bedrock::CameraBob(0, 0.1f, 0)[3].y, 0.105f, 0.0001f) << "camera vertical step";
    const auto cameraStep = bedrock::CameraBob(0.5f, 0.1f, 0);
    EXPECT_NEAR(cameraStep[3].x, -0.0234f, 0.0001f) << "camera lateral step and roll";
    EXPECT_NEAR(cameraStep[3].y, 0, 0.0001f);
    EXPECT_NEAR(cameraStep[0].y, -std::sin(glm::radians(0.18f)), 0.0001f);
    EXPECT_NEAR(bedrock::CameraBob(0, 0.1f, 30)[3].z, -0.0525f, 0.0001f) << "camera offset follows pitch";
    EXPECT_EQ(bedrock::CameraBob(70000.5f, 0.1f, 0), cameraStep)
        << "camera phase wraps before index overflow";
}

TEST_F(BedrockAnimationTest, SwapOffsets) {
    const glm::vec2 swap(0.6f, 0.4f);
    EXPECT_EQ(bedrock::FirstPersonSwapOffsets(swap, "minecraft:bow", "minecraft:stick", false, false), swap)
        << "ordinary Bedrock items follow their hand's equip height";
    EXPECT_EQ(bedrock::FirstPersonSwapOffsets(swap, "minecraft:bow", "minecraft:stick", true, false), swap);
    EXPECT_EQ(bedrock::FirstPersonSwapOffsets(swap, "minecraft:bow", "minecraft:filled_map", false, false),
              glm::vec2(0.6f, 0))
        << "the normal Bedrock swap keeps an offhand map or shield in place";
    EXPECT_EQ(bedrock::FirstPersonSwapOffsets(swap, "minecraft:bow", "minecraft:shield", false, false),
              glm::vec2(0.6f, 0));
    EXPECT_EQ(bedrock::FirstPersonSwapOffsets(swap, "minecraft:bow", "minecraft:shield", true, false),
              glm::vec2(0, 0.4f))
        << "blocking with an offhand shield holds the main hand at its current stance";
    EXPECT_EQ(bedrock::FirstPersonSwapOffsets(swap, "minecraft:bow", "minecraft:filled_map", true, false),
              swap);
}

TEST_F(BedrockAnimationTest, MapPose) {
    const auto fullMap = bedrock::FirstPersonMapPose(65, 0, 0, true, false, false);
    const auto loweredMap = bedrock::FirstPersonMapPose(0, 0, 0, true, false, false);
    const auto sideMap = bedrock::FirstPersonMapPose(65, 0, 0, false, false, false);
    const auto otherMap = bedrock::FirstPersonMapPose(65, 0, 0, false, true, false);
    EXPECT_NEAR(fullMap.paper[3].x, 0, 0.0001f) << "looking down lifts and straightens the two-handed map";
    EXPECT_GT(fullMap.paper[3].y, loweredMap.paper[3].y);
    EXPECT_NEAR(fullMap.paper[1].z, 0, 0.0001f);
    EXPECT_LT(loweredMap.paper[1].z, -0.5f);
    EXPECT_GT(glm::length(glm::vec3(fullMap.paper[0])), glm::length(glm::vec3(sideMap.paper[0])))
        << "one-handed maps shrink and move to either side without reversing the terrain";
    EXPECT_NEAR(sideMap.paper[3].x, -otherMap.paper[3].x, 0.0001f);
    EXPECT_EQ(sideMap.paper[0], otherMap.paper[0]);
    const auto swingingMap = bedrock::FirstPersonMapPose(65, 0.25f, 0, true, false, false);
    const auto swappingMap = bedrock::FirstPersonMapPose(65, 0, 1, true, false, false);
    EXPECT_LT(swingingMap.paper[3].x, fullMap.paper[3].x)
        << "the map and hands follow attacks and equipment changes";
    EXPECT_NE(swingingMap.rightArm, fullMap.rightArm);
    EXPECT_LT(swappingMap.paper[3].y, fullMap.paper[3].y);
    EXPECT_LT(swappingMap.rightArm[3].y, fullMap.rightArm[3].y);
    EXPECT_EQ(swappingMap.leftArm, fullMap.leftArm) << "the empty hand does not drop with the map";
}

TEST_F(BedrockAnimationTest, ConsumeTransform) {
    const auto consume = [](float elapsed, float duration, bool left = false, float width = 16.0f / 9.0f) {
        return bedrock::FirstPersonConsumeTransform(elapsed, duration, 0, width, left);
    };
    const auto consumeRest = consume(0, 32);
    const auto earlyBite = consume(4, 32);
    const auto fastFood = consume(4, 16);
    const auto regularBite = consume(12, 32);
    const auto openMouth = consume(14, 32);
    const auto otherHandBite = consume(12, 32, true);
    EXPECT_NEAR(consumeRest[3].x, 0.56f, 0.0001f)
        << "the consumable moves from the resting hand toward the center";
    EXPECT_NEAR(consumeRest[3].y, -0.52f, 0.0001f);
    EXPECT_NEAR(consumeRest[3].z, -0.72f, 0.0001f);
    EXPECT_LT(std::abs(earlyBite[3].x), consumeRest[3].x);
    EXPECT_GT(fastFood[3].y, earlyBite[3].y)
        << "short use durations start bobbing sooner and bites repeat every four ticks";
    EXPECT_GT(regularBite[3].y - openMouth[3].y, 0.09f);
    EXPECT_NEAR(consume(16, 32)[3].y, regularBite[3].y, 0.0001f);
    const glm::vec4 sample(0.25f, 0.5f, 0, 1);
    const auto rightBite = regularBite * sample;
    const auto leftBite = otherHandBite * sample;
    EXPECT_NEAR(rightBite.x, -leftBite.x, 0.0001f)
        << "the eating pose mirrors horizontally and drops on ultrawide screens";
    EXPECT_NEAR(rightBite.y, leftBite.y, 0.0001f);
    EXPECT_NEAR(rightBite.z, leftBite.z, 0.0001f);
    EXPECT_LT(consume(12, 32, false, 21.0f / 9.0f)[3].y, regularBite[3].y);
}

TEST_F(BedrockAnimationTest, GoatHornTransform) {
    const glm::vec4 bell(0.25f, 13.0f / 16, 0.5f, 1);
    const auto rightHornBell = bedrock::FirstPersonGoatHornTransform(0, false) * bell;
    const auto leftHornBell = bedrock::FirstPersonGoatHornTransform(0, true) * bell;
    EXPECT_LT(rightHornBell.z, 0) << "the raised horn reaches across the camera and mirrors with the hand";
    EXPECT_GT(rightHornBell.y, 0);
    EXPECT_LT(rightHornBell.x, 0);
    EXPECT_NEAR(rightHornBell.x, -leftHornBell.x, 0.0001f);
    EXPECT_NEAR(rightHornBell.y, leftHornBell.y, 0.0001f);
    EXPECT_NEAR(rightHornBell.z, leftHornBell.z, 0.0001f);
    const auto loweredHorn = bedrock::FirstPersonGoatHornTransform(1, false) * bell;
    EXPECT_LT(loweredHorn.y, rightHornBell.y) << "the horn follows the equipment transition";
}

TEST_F(BedrockAnimationTest, HeavyCoreTransform) {
    const auto core = bedrock::HeavyCoreAttachmentTransform(false);
    const auto leftCore = bedrock::HeavyCoreAttachmentTransform(true);
    EXPECT_EQ(core[3], glm::vec4(-1, 0, -2, 1))
        << "the Bedrock heavy core scales down and its wrist offset mirrors with the main hand";
    EXPECT_EQ(leftCore[3], glm::vec4(1, 0, -2, 1));
    EXPECT_EQ(glm::mat3(core), glm::mat3(0.7f));
    EXPECT_EQ(glm::mat3(leftCore), glm::mat3(core));
}

TEST_F(BedrockAnimationTest, BrushStrokes) {
    const auto brushRest = bedrock::BrushGrip(-1, false);
    const auto brushFirstStroke = bedrock::BrushGrip(3, false);
    const auto brushSecondStroke = bedrock::BrushGrip(7, false);
    EXPECT_EQ(brushRest.scale, glm::vec3(1.5f)) << "the Bedrock brush alternates two strokes every ten ticks";
    EXPECT_NEAR(brushFirstStroke.position.z - brushRest.position.z, -3, 0.0001f);
    EXPECT_NEAR(brushSecondStroke.position.z - brushRest.position.z, 3, 0.0001f);
    EXPECT_EQ(bedrock::BrushGrip(5, false).rotation, brushRest.rotation);
    EXPECT_EQ(bedrock::BrushGrip(13, false).rotation, brushFirstStroke.rotation);
    const auto brushRight = bedrock::FirstPersonBrushTransform(3, 0, 0, false);
    const auto brushLeft = bedrock::FirstPersonBrushTransform(3, 0, 0, true);
    EXPECT_NE(brushRight, bedrock::FirstPersonBrushTransform(7, 0, 0, false))
        << "both first-person brush strokes mirror across the camera";
    EXPECT_NEAR(brushRight[3].x, -brushLeft[3].x, 0.0001f);
    EXPECT_NEAR(brushRight[3].y, brushLeft[3].y, 0.0001f);
}

TEST_F(BedrockAnimationTest, SpyglassTransform) {
    const auto spyglass = bedrock::FirstPersonSpyglassTransform(0, 0, false, false, 0);
    const auto otherHand = bedrock::FirstPersonSpyglassTransform(0, 0, true, false, 0);
    EXPECT_NEAR(spyglass[3].x, -otherHand[3].x, 0.0001f)
        << "the spyglass grip mirrors for a left-handed first-person view";
    EXPECT_NEAR(spyglass[3].z, otherHand[3].z, 0.0001f);
    EXPECT_NE(bedrock::FirstPersonSpyglassTransform(0.25f, 0, false, false, 0), spyglass)
        << "the spyglass follows first-person swings and equipment changes";
    EXPECT_LT(bedrock::FirstPersonSpyglassTransform(0, 1, false, false, 0)[3].y, spyglass[3].y);
    const auto handScope = bedrock::SpyglassAttachmentTransform(false, false);
    const auto eyeScope = bedrock::SpyglassAttachmentTransform(true, false);
    const auto otherEye = bedrock::SpyglassAttachmentTransform(true, true);
    EXPECT_NEAR(handScope[3].y, -2, 0.0001f)
        << "the scoping pose attaches at eye height and mirrors for the other eye";
    EXPECT_NEAR(eyeScope[3].y, 3, 0.0001f);
    EXPECT_NEAR(eyeScope[3].x, -otherEye[3].x, 0.0001f);
    const auto lens = eyeScope * glm::vec4(-11.1f, 1, 1, 1);
    EXPECT_LT(lens.z, eyeScope[3].z) << "the barrel extends forward from the head";
}

TEST_F(BedrockAnimationTest, ShieldTransform) {
    EXPECT_TRUE(bedrock::ShieldBlocksInHand("minecraft:shield", "", true))
        << "the offhand shield takes priority when the player has two";
    EXPECT_TRUE(bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", false));
    EXPECT_FALSE(bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", true));
    EXPECT_TRUE(bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", true, true))
        << "offhand parity can select the main-hand shield";
    EXPECT_FALSE(bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", false, true));
    const auto shieldGrip = [](bool main, bool left, float ticks, bool drawing = false) {
        return bedrock::FirstPersonShieldTransform(main, left, false, 0, 0, ticks, drawing, 0);
    };
    for (const bool main : {false, true}) {
        const auto start = shieldGrip(main, !main, 0);
        const auto raised = shieldGrip(main, !main, 2);
        EXPECT_NE(start, raised) << "shield raise reaches its held pose after two ticks";
        EXPECT_EQ(raised, shieldGrip(main, !main, 6));
        EXPECT_NEAR(raised[3].x, -shieldGrip(main, main, 2)[3].x, 0.0001f)
            << "the first-person shield mirrors for left-handed players";
        const auto top = shieldGrip(main, !main, -1) * glm::vec4(0, 23, -4, 1);
        EXPECT_LT(top.z, 0) << "the resting shield plate is visible in the hand camera";
        EXPECT_LT(std::abs(top.y / top.z), std::tan(glm::radians(35.0f)));
    }
    EXPECT_LT(shieldGrip(false, true, -1)[3].z, 0) << "drawing the bow moves the offhand shield out of view";
    EXPECT_GT(shieldGrip(false, true, -1, true)[3].z, 0);
}

TEST_F(BedrockAnimationTest, ThirdPersonShieldIsHeldByItsGrip) {
    // The handle of the shield model, relative to the pivot of its bone.
    const glm::vec4 handle(0, 12.5f, 0, 1);
    const auto main = glm::vec3(bedrock::ShieldAttachmentTransform(true, false) * handle);
    const auto off = glm::vec3(bedrock::ShieldAttachmentTransform(false, true) * handle);
    EXPECT_LT(glm::distance(main, glm::vec3(0.6f, 0.5f, -0.2f)), 1e-4f);
    EXPECT_LT(glm::distance(off, glm::vec3(-0.6f, 0.5f, -0.2f)), 1e-4f);
}

TEST_F(BedrockAnimationTest, RiptideTransform) {
    const auto dive = bedrock::RiptideTransform(30, 0);
    EXPECT_NEAR(dive[1].y, -0.5f, 0.0001f) << "Riptide tilts the body along the look pitch";
    EXPECT_NEAR(dive[1].z, -std::sqrt(3.0f) / 2, 0.0001f);
    const auto spin = bedrock::RiptideTransform(0, 1.2);
    const auto laterSpin = bedrock::RiptideTransform(0, 25.2);
    EXPECT_NEAR(spin[0].y, -1, 0.0001f)
        << "Riptide spins around the tilted body at 75 degrees per tick, including fractional ticks";
    EXPECT_NEAR(spin[1].z, -1, 0.0001f);
    EXPECT_NEAR(laterSpin[0].y, spin[0].y, 0.0001f);
    const auto effect = bedrock::RiptideEffect(0);
    const auto turningEffect = bedrock::RiptideEffect(1);
    ASSERT_EQ(effect.size(), 12) << "the textured Riptide shells have separate scales and offsets";
    EXPECT_NEAR(effect[0].p[0].x, 6, 0.0001f);
    EXPECT_NEAR(effect[6].p[0].x, 12, 0.0001f);
    EXPECT_NEAR(effect[0].p[0].y, 31.2f, 0.0001f);
    EXPECT_NEAR(effect[6].p[0].y, 24, 0.0001f);
    EXPECT_NEAR(turningEffect[0].n.z, std::sin(glm::radians(50.0f)), 0.0001f)
        << "the two shells spin at separate rates";
    EXPECT_NEAR(turningEffect[6].n.z, std::sin(glm::radians(55.0f)), 0.0001f);
}

TEST_F(BedrockAnimationTest, RiptidePose) {
    Entity riptidePlayer;
    riptidePlayer.mainHand = "minecraft:trident";
    riptidePlayer.SetFlag(flag::SpinAttack);
    QueryContext riptide;
    riptide.e = &riptidePlayer;
    riptide.limbAmount = 1;
    const auto riptidePose = bedrock::PlayerPose(riptide, 0, false);
    EXPECT_EQ(riptidePose.at("leftarm").rotation, glm::vec3(-45, 0, 0))
        << "Riptide replaces walking and holding rotations with the spin pose";
    EXPECT_EQ(riptidePose.at("rightarm").rotation, glm::vec3(45, 0, 0));
    EXPECT_EQ(riptidePose.at("leftleg").rotation, glm::vec3(45, -0.1f, -0.1f));
    EXPECT_EQ(riptidePose.at("rightleg").rotation, glm::vec3(-45, 0.1f, 0.1f));
    EXPECT_NE(bedrock::JavaPlayerPose(riptide, 0, false).at("rightarm").rotation, glm::vec3(45, 0, 0))
        << "the Bedrock spin pose does not apply to a Java actor";
}

TEST_F(BedrockAnimationTest, TridentTransform) {
    QueryContext riptide;

    const auto tridentGrip = [](float ticks, bool left, bool riptide, double life) {
        return bedrock::FirstPersonTridentTransform(ticks, 0, 0, left, false, riptide, 0, life);
    };
    EXPECT_NE(tridentGrip(-1, false, false, 0), tridentGrip(0, false, false, 0))
        << "the trident lifts and then settles as charge builds";
    EXPECT_NE(tridentGrip(2.5f, false, false, 0), tridentGrip(10, false, false, 0));
    EXPECT_EQ(tridentGrip(9, false, false, 0), tridentGrip(9, false, false, 1))
        << "the trident only starts shaking at full charge";
    EXPECT_NE(tridentGrip(10, false, false, 0), tridentGrip(10, false, false, 1));
    EXPECT_EQ(tridentGrip(10, false, false, 0), tridentGrip(20, false, false, 0));
    EXPECT_EQ(tridentGrip(-1, false, true, 0), tridentGrip(10, false, true, 1))
        << "Riptide overrides the idle and charge grips";
    EXPECT_NE(tridentGrip(-1, false, true, 0), tridentGrip(-1, false, false, 0));
    EXPECT_NEAR(tridentGrip(5, false, false, 0)[3].x, -tridentGrip(5, true, false, 0)[3].x, 0.0001f)
        << "first- and third-person trident grips mirror for the other hand";
    EXPECT_NEAR(bedrock::TridentAttachmentTransform(true, false)[3].x,
                -bedrock::TridentAttachmentTransform(true, true)[3].x, 0.0001f);
    EXPECT_NE(bedrock::TridentAttachmentTransform(true, false),
              bedrock::TridentAttachmentTransform(false, false))
        << "the trident lifts above the shoulder in third person";
}

TEST_F(BedrockAnimationTest, BowFrames) {
    EXPECT_EQ(bedrock::BowFrame(-1), 0) << "bow enters its first draw frame";
    EXPECT_EQ(bedrock::BowFrame(0), 1);
    EXPECT_EQ(bedrock::BowFrame(8.99f), 1) << "bow second draw frame starts on tick nine";
    EXPECT_EQ(bedrock::BowFrame(9), 2);
    EXPECT_EQ(bedrock::BowFrame(14.99f), 2)
        << "bow third draw frame starts on tick fifteen and holds while charging";
    EXPECT_EQ(bedrock::BowFrame(15), 3);
    EXPECT_EQ(bedrock::BowFrame(72000), 3);
    const auto bowGrip = [](float ticks, bool left, double life) {
        return bedrock::FirstPersonBowTransform(ticks, 0, 0, left, false, 0, life);
    };
    EXPECT_NE(bowGrip(-1, false, 0), bowGrip(0, false, 0)) << "bow draw changes both the grip and texture";
    EXPECT_EQ(bowGrip(9, false, 0), bowGrip(9, false, 1))
        << "bow starts its first-person hand shake after ten ticks";
    EXPECT_NE(bowGrip(10, false, 0), bowGrip(10, false, 1));
    EXPECT_NEAR(bowGrip(6, false, 0)[3].x, -bowGrip(6, true, 0)[3].x, 0.0001f)
        << "bow grip mirrors around the camera";
}

TEST_F(BedrockAnimationTest, CrossbowFrames) {
    perlin::CrossbowState crossbow;
    EXPECT_EQ(bedrock::CrossbowChargeTicks(0), 25)
        << "Quick Charge reduces the Bedrock draw duration by five ticks per level";
    EXPECT_EQ(bedrock::CrossbowChargeTicks(3), 10);
    EXPECT_EQ(bedrock::CrossbowChargeTicks(10), 1) << "over-levelled enchantments keep a valid draw duration";
    EXPECT_EQ(bedrock::CrossbowFrame(crossbow, -1), -1) << "idle unloaded crossbow uses its standby texture";
    const int firstTick[] = {0, 7, 13, 17, 22};
    for (int frame = 0; frame < 5; ++frame) {
        EXPECT_EQ(bedrock::CrossbowFrame(crossbow, static_cast<float>(firstTick[frame])), frame)
            << "Bedrock crossbow switches to each of its five draw frames";
        if (frame > 0)
            EXPECT_EQ(bedrock::CrossbowFrame(crossbow, static_cast<float>(firstTick[frame]) - 0.1f),
                      frame - 1)
                << "Bedrock crossbow frame selection samples whole ticks";
    }
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, -1), "minecraft:crossbow")
        << "the Java style draws the crossbow in three stages";
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 0), "minecraft:crossbow_pulling_0");
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 14), "minecraft:crossbow_pulling_0");
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 15), "minecraft:crossbow_pulling_1");
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 25), "minecraft:crossbow_pulling_2");
    crossbow.quickCharge = 3;
    EXPECT_EQ(bedrock::CrossbowFrame(crossbow, 9.0f), 4) << "Quick Charge speeds up the draw frames";
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 6), "minecraft:crossbow_pulling_1")
        << "Quick Charge reaches every stage of the Java style too";
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 10), "minecraft:crossbow_pulling_2");
    EXPECT_FALSE(bedrock::CrossbowAwaitsLoad(crossbow, 8))
        << "only a finished draw waits for the server, for half a second at most";
    EXPECT_TRUE(bedrock::CrossbowAwaitsLoad(crossbow, 10));
    EXPECT_TRUE(bedrock::CrossbowAwaitsLoad(crossbow, 19));
    EXPECT_FALSE(bedrock::CrossbowAwaitsLoad(crossbow, 20));
    crossbow.projectile = perlin::CrossbowState::Projectile::Arrow;
    EXPECT_EQ(bedrock::CrossbowFrame(crossbow, -1), 4) << "loaded arrow selects frame four";
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, -1), "minecraft:crossbow_arrow")
        << "the Java style shows the loaded arrow, even with the button held";
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, 3), "minecraft:crossbow_arrow");
    EXPECT_FALSE(bedrock::CrossbowAwaitsLoad(crossbow, 10))
        << "a loaded crossbow has nothing left to wait for";
    crossbow.projectile = perlin::CrossbowState::Projectile::Rocket;
    EXPECT_EQ(bedrock::CrossbowFrame(crossbow, -1), 5) << "loaded rocket selects frame five";
    EXPECT_EQ(bedrock::JavaCrossbowItem(crossbow, -1), "minecraft:crossbow_firework")
        << "the Java style shows the loaded rocket";
}

TEST_F(BedrockAnimationTest, CrossbowSupportArm) {
    const perlin::CrossbowState loaded{.projectile = perlin::CrossbowState::Projectile::Arrow};
    const auto crossbowPose = [](const perlin::CrossbowState& state, float useTicks, bool left = false) {
        return bedrock::FirstPersonCrossbowPose(state, useTicks, 0, 0, left, false, 0, 0);
    };
    const auto draw = crossbowPose({}, 6);
    const auto mirrorDraw = crossbowPose({}, 6, true);
    ASSERT_TRUE(draw.supportArm.has_value()) << "the second arm grips the crossbow during its draw";
    ASSERT_TRUE(mirrorDraw.supportArm.has_value());
    EXPECT_NEAR((*draw.supportArm)[3].x, -(*mirrorDraw.supportArm)[3].x, 0.0001f)
        << "left-handed draw mirrors the loaded hand and support arm";
    EXPECT_NEAR(draw.item[3].x, -mirrorDraw.item[3].x, 0.0001f);
    EXPECT_FALSE(crossbowPose({}, -1).supportArm)
        << "standby, full draw and loaded crossbows use the resting first-person pose";
    EXPECT_FALSE(crossbowPose({}, 25).supportArm);
    EXPECT_FALSE(crossbowPose(loaded, 6).supportArm);
    perlin::CrossbowState quick;
    quick.quickCharge = 3;
    const auto quickDraw = crossbowPose(quick, 6);
    ASSERT_TRUE(quickDraw.supportArm) << "Quick Charge advances the first-person support arm";
    EXPECT_FALSE(Close((*draw.supportArm)[3].x, (*quickDraw.supportArm)[3].x));
}

TEST_F(BedrockAnimationTest, SpearSwing) {
    EXPECT_EQ(perlin::bedrock::BaseSwingTicks("minecraft:wooden_spear"), 13)
        << "only vanilla melee spears use the material swing clock";
    EXPECT_EQ(perlin::bedrock::BaseSwingTicks("minecraft:netherite_spear"), 23);
    EXPECT_EQ(perlin::bedrock::BaseSwingTicks("minecraft:trident"), 6);
    EXPECT_FALSE(perlin::bedrock::FindSpear("example:wooden_spear"));
    for (const auto& [name, item] : perlin::items::kItems) {
        if (!item.spear)
            continue;
        const auto& spear = *item.spear;
        const auto stand = bedrock::SampleSpear(spear, 0, -1);
        const float duration = static_cast<float>(spear.swingTicks) / 20;
        const auto windup = bedrock::SampleSpear(spear, 0.05f / duration, -1);
        const auto jab = bedrock::SampleSpear(spear, 0.2f / duration, -1);
        const auto recovered = bedrock::SampleSpear(spear, 1, -1);
        EXPECT_NEAR(windup.firstPosition.z, 0.65f, 0.0001f)
            << "jab pulls back and thrusts at the vanilla phase boundaries";
        EXPECT_NEAR(windup.armRotation.x, 90, 0.02f);
        EXPECT_NEAR(jab.firstPosition.z, 0, 0.0001f);
        EXPECT_LT(jab.armRotation.x, 0);
        EXPECT_LT(jab.thirdReach, 0);
        EXPECT_EQ(bedrock::SpearItemTransform(stand, 0, false),
                  bedrock::SpearItemTransform(recovered, 0, false))
            << "recovered jab uses the idle grip";
        const auto raised = bedrock::SampleSpear(spear, 0.25f, static_cast<float>(spear.raiseTicks));
        EXPECT_NEAR(raised.thirdPitch, 60, 0.0001f) << "held charge takes priority over an ongoing jab";
        EXPECT_NEAR(raised.firstRoll, -50, 0.0001f);
        EXPECT_NEAR(raised.thirdRoll, -90, 0.0001f);
        const auto sway =
            bedrock::SampleSpear(spear, 0, static_cast<float>(spear.raiseTicks + spear.dismountTicks));
        const auto exhausted =
            bedrock::SampleSpear(spear, 0, static_cast<float>(spear.raiseTicks + spear.damageTicks));
        EXPECT_NEAR(sway.firstRoll, 40, 0.0001f)
            << "charge sways after the dismount window and returns to idle after exhaustion";
        EXPECT_NEAR(sway.thirdRoll, 0, 0.0001f);
        EXPECT_NEAR(exhausted.thirdPitch, 0, 0.0001f);
        EXPECT_NEAR(exhausted.armRotation.x, 0, 0.0001f);
        const auto right = bedrock::SpearItemTransform(windup, 0, false);
        const auto left = bedrock::SpearItemTransform(windup, 0, true);
        EXPECT_NEAR(right[3].x, -left[3].x, 0.0001f) << "first-person spear mirrors with handedness";
        EXPECT_NEAR(right[3].z, left[3].z, 0.0001f);
    }
}

TEST_F(BedrockAnimationTest, SpearRecoil) {
    using namespace std::chrono_literals;
    perlin::bedrock::SpearRecoil recoil;
    const perlin::bedrock::SpearRecoil::Time impact(1s);
    EXPECT_LT(recoil.Age(impact), 0) << "a charge without contact has no recoil";
    recoil.Hit(impact);
    EXPECT_NEAR(bedrock::SpearRecoilOffset(recoil.Age(impact + 50ms)), 1.5f / 16, 0.0001f)
        << "kinetic recoil initially retracts the spear";
    recoil.Hit(impact + 50ms);
    EXPECT_NEAR(bedrock::SpearRecoilOffset(recoil.Age(impact + 100ms)), 7.5f / 16, 0.0001f)
        << "an early repeat hit does not interrupt the recoil peak";
    EXPECT_NEAR(bedrock::SpearRecoilOffset(recoil.Age(impact + 200ms)), 6.0f / 16, 0.0001f)
        << "kinetic recoil begins to extend the spear again";
    recoil.Hit(impact + 300ms);
    EXPECT_NEAR(bedrock::SpearRecoilOffset(recoil.Age(impact + 600ms)), 7.5f / 16, 0.0001f)
        << "a hit in the last five ticks starts another recoil after the current one";
    EXPECT_LT(recoil.Age(impact + 1s), 0) << "completed recoil restores the held pose";
    EXPECT_NEAR(bedrock::SpearRecoilOffset(-1), 0, 0.0001f);
    const auto atRest = bedrock::SpearItemTransform({}, 0, false);
    const auto recoiled = bedrock::SpearItemTransform({}, 0, false, 7.5f / 16);
    EXPECT_NEAR(glm::length(recoiled[3] - atRest[3]), 7.5f / 16, 0.0001f)
        << "first-person recoil translates the spear without changing its orientation";
    EXPECT_EQ(recoiled[0], atRest[0]);
}

TEST_F(BedrockAnimationTest, FirstPersonSpear) {
    using namespace std::chrono_literals;

    const auto spearRest = bedrock::FirstPersonSpearTransform({}, 0, false, false, 0, 0);
    const auto leftSpear = bedrock::FirstPersonSpearTransform({}, 0, true, false, 0, 0);
    const auto loweredSpear = bedrock::FirstPersonSpearTransform({}, 1, false, false, 0, 0);
    const auto contactSpear = bedrock::FirstPersonSpearTransform({}, 0, false, false, 7.5f / 16, 0);
    EXPECT_GT(spearRest[3].x, 0) << "the Bedrock tip sits upright in front of the camera in either hand";
    EXPECT_GT(spearRest[3].y, 0);
    EXPECT_LT(spearRest[3].z, 0);
    EXPECT_NEAR(spearRest[3].x, -leftSpear[3].x, 0.0001f);
    EXPECT_NEAR(spearRest[3].z, leftSpear[3].z, 0.0001f);
    EXPECT_NEAR(spearRest[3].y - loweredSpear[3].y, kBedrockPlayerModelScale * 10.0f / 16, 0.0001f)
        << "equip lowers the whole grip and contact retracts along the shaft";
    EXPECT_NEAR(glm::length(contactSpear[3] - spearRest[3]), kBedrockPlayerModelScale * 7.5f / 16, 0.0001f);
}

TEST_F(BedrockAnimationTest, TextureMeshesUseCubicVoxels) {
    using namespace std::chrono_literals;

    perlin::attachable::GeometryLibrary meshLibrary;
    meshLibrary.Load(R"({"format_version":"1.16.0","minecraft:geometry":[{
        "description":{"identifier":"geometry.test_mesh","texture_width":32,"texture_height":16},
        "bones":[{"name":"test","texture_meshes":[{"texture":"test","use_pixel_depth":false}]}]
    }]})");
    const auto* meshGeometry = meshLibrary.Find("geometry.test_mesh");
    ASSERT_NE(meshGeometry, nullptr) << "load synthetic voxel geometry";
    perlin::Texture meshTexture;
    meshTexture.width = 32;
    meshTexture.height = 16;
    meshTexture.pixels.resize(32 * 16 * 4, 255);
    perlin::attachable::BuiltMesh voxelMesh;
    perlin::attachable::BuildMesh(*meshGeometry, {},
                                  [&](const std::string&) {
                                      return &meshTexture;
                                  },
                                  voxelMesh, {});
    ASSERT_FALSE(voxelMesh.extras.empty()) << "the texture mesh has front and back faces";
    EXPECT_GE(voxelMesh.extras.front().quads.size(), 2);
    const auto& faces = voxelMesh.extras.front().quads;
    EXPECT_NEAR(faces[0].p[2].x, 16, 0.0001f)
        << "texture-depth mode uses cubic voxels even with a non-square texture";
    EXPECT_NEAR(faces[0].p[2].z, 8, 0.0001f);
    EXPECT_NEAR(faces[0].p[0].y - faces[1].p[0].y, 0.5f, 0.0001f);
}

TEST_F(BedrockAnimationTest, WalkingPose) {
    using namespace std::chrono_literals;

    const auto walking = pose();
    EXPECT_NEAR(walking.at("head").rotation.y, 10, 0.0001f) << "wrap head yaw";
    EXPECT_NEAR(walking.at("rightarm").rotation.x, -57.3f, 0.0001f) << "forward arm swing";
    EXPECT_NEAR(walking.at("leftleg").rotation.x, -80.22f, 0.0001f) << "opposite leg swing";
    player.molangVariables.Set("tcos0", 400);
    player.molangVariables.Set("attack_time", 1);
    EXPECT_EQ(pose().at("rightarm").rotation, walking.at("rightarm").rotation)
        << "pack variables changed native stride";
    player.mainHand = "minecraft:stick";
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -46.65f, 0.0001f) << "reduce stride with a held item";
}

TEST_F(BedrockAnimationTest, SpyglassAndBrushPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    for (const char* tool : {"minecraft:brush", "minecraft:spyglass"}) {
        player.mainHand = tool;
        player.offHand = "minecraft:stick";
        const float restingRoll = pose().at("leftarm").rotation.z;
        EXPECT_LT(restingRoll, 0) << "holding a brush or spyglass keeps the idle sway";
        c.using_ = c.useOffhand = true;
        EXPECT_NEAR(pose().at("leftarm").rotation.z, restingRoll, 0.0001f)
            << "using the other hand keeps the idle sway";
        c.useOffhand = false;
        EXPECT_NEAR(pose().at("leftarm").rotation.z, 0, 0.0001f)
            << "using a brush or spyglass steadies the free arm";
        EXPECT_NEAR(bedrock::JavaPlayerPose(c, 0, false).at("leftarm").rotation.z, restingRoll, 0.0001f)
            << "a Java player keeps the idle sway";
        std::swap(player.mainHand, player.offHand);
        c.useOffhand = true;
        EXPECT_NEAR(pose().at("rightarm").rotation.z, 0, 0.0001f)
            << "using the tool offhand steadies the main arm";
        c.using_ = c.useOffhand = false;
    }
}

TEST_F(BedrockAnimationTest, GoatHornPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    player.mainHand = "minecraft:goat_horn";
    player.offHand = player.mainHand;
    player.molangVariables.Set("is_tooting_goat_horn", 1);
    EXPECT_FALSE(pose().contains("rightitem")) << "a pack variable cannot raise an idle horn";
    c.using_ = true;
    c.pitch = -50;
    const auto horn = pose();
    EXPECT_EQ(horn.at("rightarm").rotation, glm::vec3(-136, -20, 5))
        << "the horn turns at the wrist while sounding and stops the idle arm sway";
    EXPECT_EQ(horn.at("rightitem").position, glm::vec3(4, 0, 1));
    EXPECT_EQ(horn.at("rightitem").rotation, glm::vec3(15, 0, 100));
    EXPECT_FALSE(horn.contains("leftitem"));
    EXPECT_NEAR(horn.at("leftarm").rotation.z, 0, 0.0001f);
    c.useOffhand = true;
    const auto leftHorn = pose();
    EXPECT_EQ(leftHorn.at("leftitem").position, glm::vec3(-4, 0, 1))
        << "the horn pose mirrors on the hand actually in use";
    EXPECT_EQ(leftHorn.at("leftitem").rotation, glm::vec3(15, 0, -100));
    EXPECT_FALSE(leftHorn.contains("rightitem"));
    c.using_ = c.useOffhand = false;
    c.pitch = 0;
    player.offHand.clear();
}

TEST_F(BedrockAnimationTest, ToolsKeepTheWalk) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;

    c.using_ = true;
    for (const char* tool : {"minecraft:brush", "minecraft:goat_horn", "minecraft:spyglass"}) {
        player.mainHand = tool;
        const float idlePitch = pose().at("rightarm").rotation.x;
        c.limbAmount = 1;
        EXPECT_NEAR(pose().at("rightarm").rotation.x, idlePitch - 28.65f, 0.0001f)
            << "Bedrock tool use retains the held-item walk motion in either hand";
        EXPECT_NEAR(pose(0, true).at("leftarm").rotation.x, idlePitch + 28.65f, 0.0001f);
        c.limbAmount = 0;
        EXPECT_NEAR(bedrock::JavaPlayerPose(c, 0, false).at("rightarm").rotation.x, idlePitch + 18, 0.0001f)
            << "a Java player aims a tool without the walk motion";
        player.flags = flag::Sneaking;
        const float expectedDrop = player.mainHand == "minecraft:spyglass" ? 20.7f : 5.7f;
        EXPECT_NEAR(pose().at("rightarm").rotation.x, idlePitch - expectedDrop, 0.0001f)
            << "Bedrock tool use layers over crouching";
        player.flags = 0;
    }
}

TEST_F(BedrockAnimationTest, SwimStrokeOverridesTheSpyglass) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;

    c.using_ = true;
    player.mainHand = "minecraft:spyglass";
    player.flags = flag::Swimming;
    c.swimAmount = 1;
    const auto aimingInWater = pose().at("rightarm").rotation;
    c.using_ = false;
    EXPECT_EQ(aimingInWater, pose().at("rightarm").rotation)
        << "the swim stroke takes precedence over spyglass aim";
    c.swimAmount = 0;
    player.flags = 0;
}

TEST_F(BedrockAnimationTest, SpearPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    player.mainHand = "minecraft:wooden_spear";
    std::array<bedrock::SpearAttachmentMotion, 2> holdGrip, jabGrip;
    const auto spearHold = bedrock::PlayerPose(c, 0, false, false, &holdGrip);
    const auto spearJab = bedrock::PlayerPose(c, 0.2f / 0.65f, true, false, &jabGrip);
    EXPECT_NEAR(spearHold.at("rightarm").rotation.x, -30, 0.0001f)
        << "third-person ready grip aims the spear with the leading arm";
    EXPECT_NEAR(spearHold.at("rightitem").position.z, -1.5f, 0.0001f);
    EXPECT_LT(spearJab.at("leftarm").rotation.x, -30)
        << "third-person jab keeps the left-hand anchor and extends the spear from it";
    EXPECT_NEAR(spearJab.at("leftitem").position.z, -1.5f, 0.0001f);
    EXPECT_LT(jabGrip[true].reach, 0);
    EXPECT_NEAR(holdGrip[false].reach, 0, 0.0001f);
    EXPECT_FALSE(pose().contains("rightitem")) << "spear pose requires Bedrock Animations";
    const auto spearPitch = [&] {
        return bedrock::PlayerPose(c, 0, false, false, &holdGrip).at("rightarm").rotation.x;
    };
    c.pitch = 25;
    c.swimAmount = 0.5f;
    EXPECT_NEAR(spearPitch(), -5, 0.0001f) << "the spear returns to standing aim as the swim pose fades out";
    c.swimAmount = 0;
    player.flags = flag::Swimming;
    EXPECT_NEAR(spearPitch(), -115, 0.0001f) << "swimming sets spear pitch as soon as the swim starts";
    player.flags = flag::Gliding;
    EXPECT_NEAR(spearPitch(), -115, 0.0001f) << "gliding holds the spear at a fixed pitch";
    player.flags = 0;
    player.crawling = true;
    EXPECT_NEAR(spearPitch(), -90, 0.0001f) << "crawling aims the spear with the head";
    player.crawling = false;
    c.pitch = 0;
    player.offHand = player.mainHand;
    const auto bothSpears = bedrock::PlayerPose(c, 0, false, false, &holdGrip);
    const auto mainJab = bedrock::PlayerPose(c, 0.2f / 0.65f, false, false, &jabGrip);
    EXPECT_EQ(mainJab.at("leftarm").rotation, bothSpears.at("leftarm").rotation)
        << "the offhand spear keeps its resting pose through a main-hand jab";
    EXPECT_NEAR(jabGrip[true].reach, 0, 0.0001f);
    EXPECT_LT(jabGrip[false].reach, 0);
    const auto offJab = bedrock::PlayerPose(c, 0.2f / 0.65f, false, true, &jabGrip);
    EXPECT_EQ(offJab.at("rightarm").rotation, bothSpears.at("rightarm").rotation)
        << "the offhand jabs with its own spear";
    EXPECT_NEAR(jabGrip[false].reach, 0, 0.0001f);
    EXPECT_LT(jabGrip[true].reach, 0);
    c.using_ = c.useOffhand = true;
    c.usedTicks = 10;
    const auto offCharge = bedrock::PlayerPose(c, 0, false, false, &holdGrip);
    EXPECT_NE(offCharge.at("leftarm").rotation, bothSpears.at("leftarm").rotation)
        << "the arm and item rotation charge on the active hand alone";
    EXPECT_EQ(offCharge.at("rightarm").rotation, bothSpears.at("rightarm").rotation);
    EXPECT_NE(holdGrip[true].roll, 0);
    EXPECT_NEAR(holdGrip[false].roll, 0, 0.0001f);
    c.swimAmount = 1;
    const auto swimming = bedrock::PlayerPose(c, 0, false, false, &holdGrip);
    const auto swimmingLeft = bedrock::PlayerPose(c, 0, true, false, &holdGrip);
    EXPECT_NEAR(swimming.at("leftarm").rotation.x, swimmingLeft.at("rightarm").rotation.x, 0.0001f)
        << "during swimming the offhand spear mirrors the pitch for either handedness";
    EXPECT_NEAR(swimming.at("leftitem").rotation.x, swimmingLeft.at("rightitem").rotation.x, 0.0001f);
    c.swimAmount = 0;
    c.using_ = c.useOffhand = false;
    c.usedTicks = 0;
    player.offHand.clear();
    player.mainHand.clear();
}

TEST_F(BedrockAnimationTest, AttackPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    std::array<bedrock::SpearAttachmentMotion, 2> jabGrip;
    const auto attack = pose(0.25f);
    const auto mirrored = pose(0.25f, true);
    const auto offhand = bedrock::PlayerPose(c, 0.25f, false, true);
    const auto leftHandedOffhand = bedrock::PlayerPose(c, 0.25f, true, true);
    EXPECT_LT(attack.at("rightarm").rotation.x, attack.at("leftarm").rotation.x) << "main arm leads attack";
    EXPECT_EQ(attack.at("rightarm").rotation.y, -mirrored.at("leftarm").rotation.y) << "mirror swing yaw";
    EXPECT_EQ(offhand.at("leftarm").rotation, mirrored.at("leftarm").rotation)
        << "offhand attacks lead with the opposite arm for either handedness";
    EXPECT_EQ(leftHandedOffhand.at("rightarm").rotation, attack.at("rightarm").rotation);
    constexpr float peakTwist = 0.0625f;
    EXPECT_NEAR(pose(peakTwist).at("body").rotation.y, 10, 0.0001f)
        << "Bedrock melee twists the torso by ten degrees toward the attacking hand";
    EXPECT_NEAR(pose(peakTwist, true).at("body").rotation.y, -10, 0.0001f);
    EXPECT_NEAR(bedrock::PlayerPose(c, peakTwist, false, true).at("body").rotation.y, -10, 0.0001f);
    EXPECT_NEAR(bedrock::JavaPlayerPose(c, peakTwist, false).at("body").rotation.y, 5, 0.0001f)
        << "a Java player twists less in the Bedrock look";
    player.mainHand = "minecraft:diamond_sword";
    player.offHand = "minecraft:diamond_spear";
    const auto offhandJab = bedrock::PlayerPose(c, peakTwist, false, true, &jabGrip);
    EXPECT_NEAR(offhandJab.at("body").rotation.y, -10, 0.0001f)
        << "an offhand spear jab extends its own grip without restarting the sword arm";
    EXPECT_LT(jabGrip[true].reach, 0);
    EXPECT_EQ(offhandJab.at("rightarm").rotation, pose().at("rightarm").rotation);
    std::swap(player.mainHand, player.offHand);
    const auto rightJab = bedrock::PlayerPose(c, peakTwist, false, false, &jabGrip);
    EXPECT_NEAR(rightJab.at("body").rotation.y, 10, 0.0001f)
        << "a right-hand spear jab applies the torso twist only once";
    EXPECT_LT(jabGrip[false].reach, 0);
    player.mainHand.clear();
    player.offHand.clear();
    EXPECT_EQ(pose(1).at("rightarm").rotation, pose().at("rightarm").rotation)
        << "finished swing returns to idle";
}

TEST_F(BedrockAnimationTest, CrouchingKeepsTheHeadAim) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    constexpr float peakTwist = 0.0625f;

    player.flags = flag::Sneaking;
    EXPECT_NEAR(pose().at("root").rotation.x, 28, 0.0001f) << "crouch at the root";
    perlin::attachable::Geometry aimRig;
    aimRig.bones.resize(3);
    aimRig.bones[0].name = "root";
    aimRig.bones[1].name = "body";
    aimRig.bones[1].parent = 0;
    auto& headBone = aimRig.bones[2];
    headBone.name = "head";
    headBone.parent = 1;
    headBone.pivot.y = 24;
    c.pitch = 20;
    const auto crouchingAttack = pose(peakTwist);
    perlin::attachable::BoneMatrixMemo memo;
    std::vector<glm::mat4> aimBones;
    perlin::attachable::ComputeBoneMatrices(aimRig, crouchingAttack, nullptr, nullptr, aimBones, &memo);
    const auto look = perlin::attachable::EulerZYX({20, 10, 0});
    for (glm::length_t axis = 0; axis < 3; ++axis)
        EXPECT_LT(glm::length(aimBones[2][axis] - look[axis]), 0.0001f)
            << "crouching and swinging keep the Bedrock head aligned with the look direction";
    const glm::vec4 neck(headBone.pivot, 1);
    const glm::vec4 movedNeck(headBone.pivot + crouchingAttack.at("head").position, 1);
    EXPECT_LT(glm::length(aimBones[2] * neck - aimBones[1] * movedNeck), 0.0001f)
        << "the aim keeps the neck attached to the crouching torso";
    perlin::attachable::BoneWorlds armorBones;
    perlin::attachable::ComputeBoneWorlds(aimRig, crouchingAttack, armorBones);
    EXPECT_EQ(armorBones.at("head"), aimBones[2]) << "armor and skin use the same head orientation";
    EXPECT_FALSE(bedrock::JavaPlayerPose(c, 0, false).at("head").entityRelativeRotation)
        << "the head of a Java player turns with its body";
}

TEST_F(BedrockAnimationTest, RidingPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    c.pitch = 0;
    player.flags = flag::Riding;
    EXPECT_NEAR(pose().at("leftleg").rotation.y, -18, 0.0001f) << "riding leg spread";
    for (const auto* mount :
         {"minecraft:boat", "minecraft:chest_boat", "minecraft:minecart", "minecraft:strider"}) {
        player.riderRootYOffset = bedrock::RiderRootYOffset(mount);
        const auto seated = pose();
        EXPECT_NEAR(seated.at("root").position.y, -3, 0.0001f)
            << "Bedrock lowers the mounted pose for a boat, minecart or strider";
        EXPECT_NEAR(seated.at("rightleg").rotation.x, -81, 0.0001f);
        EXPECT_NEAR(seated.at("leftarm").rotation.x, -36, 0.0001f);
    }
    EXPECT_NEAR(bedrock::RiderRootYOffset("minecraft:horse"), 0, 0.0001f)
        << "a horse uses the normal riding height";
    BedrockRiderRotation seatTurn{true, 35, -90};
    EXPECT_NEAR(seatTurn.BodyYaw(100, 25), 10, 0.0001f)
        << "a locked seat fixes the torso and limits the view symmetrically around its heading";
    EXPECT_NEAR(seatTurn.ViewYaw(100, 100, 0), 45, 0.0001f);
    EXPECT_NEAR(seatTurn.ViewYaw(100, -90, 0), -25, 0.0001f);
    EXPECT_NEAR(seatTurn.ViewYaw(-80, -178, 15), -163, 0.0001f)
        << "a turning mount carries the rider's view across the yaw wrap";
    seatTurn.Merge({false, {}, {}});
    EXPECT_NEAR(seatTurn.BodyYaw(100, 25), 25, 0.0001f)
        << "an unlocked seat follows the rider and leaves the view free";
    EXPECT_NEAR(seatTurn.ViewYaw(100, 25, 30), 25, 0.0001f);
    player.flags = 0;
    EXPECT_FALSE(pose().contains("root")) << "dismounting stops the rider's root offset";
    player.riderRootYOffset = 0;
}

TEST_F(BedrockAnimationTest, BowPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    c.using_ = true;
    player.mainHand = "minecraft:bow";
    c.maxUseTicks = 72000;
    EXPECT_FALSE(pose().contains("rightitem")) << "bow only twists the wrist after the draw starts";
    c.usedTicks = 1;
    const auto bow = pose();
    EXPECT_NEAR(bow.at("leftarm").rotation.y, 37.5f, 0.0001f) << "draw bow with both arms";
    EXPECT_NEAR(bow.at("rightarm").rotation.x, -90, 0.0001f);
    EXPECT_NEAR(bow.at("rightitem").rotation.y, -10, 0.0001f)
        << "the drawing hand twists the held bow inward";
    EXPECT_NEAR(pose(0, true).at("leftitem").rotation.y, 10, 0.0001f);
}

TEST_F(BedrockAnimationTest, CrossbowPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    c.using_ = true;
    c.maxUseTicks = 72000;
    player.mainHand = "minecraft:crossbow";
    c.usedTicks = 25;
    EXPECT_NEAR(pose().at("leftarm").rotation.y, 30, 0.0001f) << "crossbow reaches full draw";
    c.usedTicks = 10;
    const float unenchantedDraw = pose().at("leftarm").rotation.y;
    player.mainHandCrossbow.quickCharge = 3;
    EXPECT_LT(unenchantedDraw, 30) << "Quick Charge speeds up the third-person bow arm";
    EXPECT_NEAR(pose().at("leftarm").rotation.y, 30, 0.0001f);
    player.mainHandCrossbow.projectile = perlin::CrossbowState::Projectile::Arrow;
    c.using_ = false;
    c.blocking = true;
    player.offHand = "minecraft:shield";
    const auto loadedShield = pose().at("leftitem");
    EXPECT_NEAR(loadedShield.position.x, 2.5f, 0.0001f)
        << "the offhand shield tucks away from the loaded crossbow";
    EXPECT_NEAR(loadedShield.rotation.y, 10, 0.0001f);
    player.mainHand = "minecraft:shield";
    EXPECT_TRUE(pose().contains("leftitem")) << "only the offhand shield raises when both hands hold shields";
    EXPECT_FALSE(pose().contains("rightitem"));
    c.offhandParity = true;
    EXPECT_TRUE(pose().contains("rightitem")) << "offhand parity raises the active main-hand shield";
    EXPECT_FALSE(pose().contains("leftitem"));
    c.offhandParity = false;
    player.offHand.clear();
    EXPECT_NEAR(pose().at("rightitem").rotation.y, -60, 0.0001f)
        << "the main-hand shield turns in front of the player";
    player.mainHand = "minecraft:crossbow";
    c.blocking = false;
    const auto crossbowAim = [&](bool left) {
        auto p = pose(0, left);
        bedrock::HoldCrossbow(p, c, left);
        return p;
    };
    const auto aimed = crossbowAim(false);
    const auto leftAimed = crossbowAim(true);
    EXPECT_NEAR(aimed.at("rightarm").rotation.x, -93, 0.0001f)
        << "loaded crossbow aims with both arms and follows the player's head";
    EXPECT_NEAR(aimed.at("leftarm").rotation.y, 47, 0.0001f);
    EXPECT_NEAR(leftAimed.at("leftarm").rotation.x, -93, 0.0001f);
    EXPECT_NEAR(leftAimed.at("rightarm").rotation.y, -32, 0.0001f);
    player.flags = flag::Swimming;
    EXPECT_EQ(crossbowAim(false).at("rightarm").rotation, pose().at("rightarm").rotation)
        << "the loaded crossbow preserves swimming arm rotation";
}

TEST_F(BedrockAnimationTest, TridentAndFoodPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    c.maxUseTicks = 72000;
    player.flags = 0;
    c.using_ = true;
    player.mainHand = "minecraft:trident";
    c.usedTicks = 0;
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -152.5f, 0.0001f)
        << "trident charge retains part of the resting arm pitch";
    c.usedTicks = 10;
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -175, 0.0001f)
        << "trident reaches full charge and cancels the resting arm roll on either hand";
    EXPECT_NEAR(pose(0, true).at("leftarm").rotation.z, 0, 0.0001f);
    player.mainHand = "minecraft:apple";
    c.maxUseTicks = 32;
    c.usedTicks = 4;
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -48, 0.0001f) << "food rises during the first eight ticks";
    c.usedTicks = 8;
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -78, 0.0001f);
    c.usedTicks = 11;
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -69.5625f, 0.0001f) << "each bite lowers the arm again";
    c.usedTicks = 12;
    EXPECT_NEAR(pose().at("rightarm").rotation.x, -78, 0.0001f);
    c.using_ = false;
}

TEST_F(BedrockAnimationTest, ItemUseMovesTheArmsWithoutJumps) {
    struct Use {
        const char* item;
        float start, end, duration;
    };
    constexpr int stepsPerTick = 12;
    // The bow and the crossbow snap to the aim when the draw starts, in the pack too.
    for (const auto& [item, start, end, duration] : {Use{"minecraft:apple", 0, 32, 32},
                                                     {"minecraft:dried_kelp", 0, 16, 16},
                                                     {"minecraft:honey_bottle", 0, 40, 40},
                                                     {"minecraft:bow", 0.1f, 40, 72000},
                                                     {"minecraft:crossbow", 0, 25, 25},
                                                     {"minecraft:trident", 0, 30, 72000},
                                                     {"minecraft:iron_spear", 0, 260, 72000}}) {
        player.mainHand = item;
        c.using_ = true;
        c.maxUseTicks = duration;
        for (const uint64_t flags : {uint64_t{0}, uint64_t{flag::Sneaking}, uint64_t{flag::Riding}}) {
            player.flags = flags;
            std::optional<perlin::attachable::Pose> last;
            for (int step = 0; step <= (end - start) * stepsPerTick; ++step) {
                c.usedTicks = start + static_cast<float>(step) / stepsPerTick;
                c.life = c.usedTicks / 20;
                std::array<bedrock::SpearAttachmentMotion, 2> spears;
                auto now = bedrock::PlayerPose(c, 0, false, false, &spears);
                for (const char* bone : {"rightarm", "leftarm", "rightitem"}) {
                    if (last)
                        for (int axis = 0; axis < 3; ++axis)
                            ASSERT_LT(std::abs(now[bone].rotation[axis] - (*last)[bone].rotation[axis]), 2)
                                << item << ": " << bone << " after " << c.usedTicks << " ticks";
                }
                last = std::move(now);
            }
        }
    }
}

TEST(HeldSprite, SitsInTheHandLikeTheGame) {
    using perlin::HeldGrip;
    struct Case {
        HeldGrip grip;
        bool left;
        glm::vec3 bottomLeft, bottomRight, topLeft;
    };
    // Pixels from the shoulder with Y down, computed from the game's own chain of moves.
    const Case flat{HeldGrip::Flat,
                    false,
                    {4.314f, 9.516f, 0.526f},
                    {-4.211f, 7.246f, -1.255f},
                    {6.591f, 7.632f, -7.975f}};
    Case flatLeft = flat, totem = flat;
    flatLeft.left = true;
    totem.grip = HeldGrip::Totem;
    for (const auto& [grip, left, bottomLeft, bottomRight, topLeft] : {flat,
                                                                       flatLeft,
                                                                       totem,
                                                                       Case{HeldGrip::Tool,
                                                                            false,
                                                                            {-0.685f, 9.887f, 4.626f},
                                                                            {-1.87f, -2.35f, -3.968f},
                                                                            {-0.133f, 18.467f, -7.665f}},
                                                                       {HeldGrip::Tool,
                                                                        true,
                                                                        {0.915f, 9.887f, 4.626f},
                                                                        {-0.27f, -2.35f, -3.968f},
                                                                        {1.467f, 18.467f, -7.665f}},
                                                                       {HeldGrip::Rod,
                                                                        false,
                                                                        {-1.315f, 8.5f, 5.387f},
                                                                        {-0.13f, 18.095f, -6.081f},
                                                                        {-1.867f, -2.969f, -4.265f}},
                                                                       {HeldGrip::Rod,
                                                                        true,
                                                                        {0.685f, 8.5f, 5.387f},
                                                                        {1.87f, 18.095f, -6.081f},
                                                                        {0.133f, -2.969f, -4.265f}},
                                                                       {HeldGrip::Arrow,
                                                                        false,
                                                                        {3.314f, 9.516f, 0.526f},
                                                                        {-5.211f, 7.246f, -1.255f},
                                                                        {5.591f, 7.632f, -7.975f}},
                                                                       {HeldGrip::Arrow,
                                                                        true,
                                                                        {5.314f, 9.516f, 1.526f},
                                                                        {-3.211f, 7.246f, -0.255f},
                                                                        {7.591f, 7.632f, -6.975f}},
                                                                       {HeldGrip::Totem,
                                                                        true,
                                                                        {5.808f, 8.208f, -0.909f},
                                                                        {-2.71f, 9.107f, 1.855f},
                                                                        {2.917f, 6.461f, -9.251f}}}) {
        SCOPED_TRACE(testing::Message() << "grip " << int(grip) << (left ? " left" : " right"));
        const auto sprite = bedrock::HeldSpriteTransform(grip, left);
        const auto corner = [&](float x, float y) {
            return 16.0f * glm::vec3(sprite * glm::vec4(x, y, 0.5f, 1));
        };
        EXPECT_LT(glm::distance(corner(0, 0), bottomLeft), 0.002f);
        EXPECT_LT(glm::distance(corner(1, 0), bottomRight), 0.002f);
        EXPECT_LT(glm::distance(corner(0, 1), topLeft), 0.002f);
        EXPECT_GT(glm::determinant(glm::mat3(sprite)), 0) << "the faces of the sprite keep their winding";
    }
}

TEST(HeldBlock, SitsInTheHandLikeTheGame) {
    for (const bool low : {false, true}) {
        const auto block = bedrock::HeldBlockTransform(low);
        // A carpet lies at the bottom of its cube, so the game lifts the cube by two and a half pixels.
        const glm::vec3 lift(0, low ? 2.5f : 0.0f, 0);
        const auto corner = [&](float x, float y) {
            return 16.0f * glm::vec3(block * glm::vec4(x, y, 0, 1)) + lift;
        };
        EXPECT_LT(glm::distance(corner(0, 0), glm::vec3(3.243f, 12.819f, -2.974f)), 0.002f);
        EXPECT_LT(glm::distance(corner(1, 0), glm::vec3(-1, 14.27f, -6.961f)), 0.002f);
        EXPECT_LT(glm::distance(corner(0, 1), glm::vec3(3.243f, 7.181f, -5.026f)), 0.002f);
        EXPECT_GT(glm::determinant(glm::mat3(block)), 0);
    }
}

TEST(HeldItemBone, MovesTheItemWithThePackAndRestsAtTheArm) {
    for (const bool left : {false, true}) {
        const float side = left ? -1.0f : 1.0f;
        const auto toModel = glm::scale(glm::mat4(1), glm::vec3(16, -16, 16));
        const auto bone = glm::translate(glm::mat4(1), glm::vec3(-6 * side, 15, 1));
        const auto arm = glm::translate(glm::mat4(1), glm::vec3(-5 * side, 22, 0)) * toModel;
        const auto shoulder = bedrock::ShoulderOfItemBone(bone, left);
        for (int column = 0; column < 4; ++column) {
            EXPECT_LT(glm::distance(shoulder[column], arm[column]), 1e-4f) << left;
        }
        // Whatever turns the bone turns the item around the bone.
        const auto brush = bedrock::BrushGrip(-1, left);
        const auto grip = glm::translate(glm::mat4(1), brush.position) *
                          perlin::attachable::EulerZYX(brush.rotation) *
                          glm::scale(glm::mat4(1), brush.scale);
        const auto moved = bedrock::ShoulderOfItemBone(bone * grip, left);
        const auto expected = bone * grip * glm::inverse(bone) * arm;
        for (int column = 0; column < 4; ++column) {
            EXPECT_LT(glm::distance(moved[column], expected[column]), 1e-3f) << left;
        }
    }
}

TEST_F(BedrockAnimationTest, SwimBlend) {
    using namespace std::chrono_literals;
    Entity swimmer;
    bedrock::SwimBlend swimBlend;
    swimmer.crawling = true;
    swimBlend.Tick(swimmer);
    EXPECT_NEAR(swimBlend.Sample(0), 0, 0.0001f)
        << "crawl starts the ten-tick swim blend and interpolates between ticks";
    EXPECT_NEAR(swimBlend.Sample(0.5f), 0.05f, 0.0001f);
    EXPECT_NEAR(swimBlend.Sample(1), 0.1f, 0.0001f);
    for (int tick = 0; tick < 4; ++tick)
        swimBlend.Tick(swimmer);
    EXPECT_NEAR(swimBlend.Sample(1), 0.5f, 0.0001f) << "crawl reaches half tilt after five ticks";
    swimmer.crawling = false;
    swimmer.SetFlag(flag::Swimming);
    for (int tick = 0; tick < 7; ++tick)
        swimBlend.Tick(swimmer);
    EXPECT_NEAR(swimBlend.Sample(0), 1, 0.0001f)
        << "swimming continues the crawl blend and clamps at full tilt";
    EXPECT_NEAR(swimBlend.Sample(1), 1, 0.0001f);
    swimmer.flags = 0;
    for (int tick = 0; tick < 5; ++tick)
        swimBlend.Tick(swimmer);
    EXPECT_NEAR(swimBlend.Sample(1), 0.5f, 0.0001f) << "standing up recovers half the tilt after five ticks";
    for (int tick = 0; tick < 7; ++tick)
        swimBlend.Tick(swimmer);
    EXPECT_NEAR(swimBlend.Sample(0), 0, 0.0001f) << "swim blend settles at zero";
    EXPECT_NEAR(swimBlend.Sample(1), 0, 0.0001f);
}

TEST_F(BedrockAnimationTest, EnteringTheWater) {
    using namespace std::chrono_literals;
    Entity swimmer;

    QueryContext transition;
    transition.e = &swimmer;
    transition.pitch = 30;
    transition.limbAmount = 1;
    transition.swimAmount = 0.25f;
    transition.swimTime = 0.7f;
    swimmer.SetFlag(flag::Swimming);
    const auto enteringWater = bedrock::PlayerPose(transition, 0, false);
    EXPECT_NEAR(enteringWater.at("root").rotation.x, 30, 0.0001f)
        << "the stroke uses its full angle while the trunk, head, and kick ease into swimming";
    EXPECT_NEAR(enteringWater.at("head").rotation.x, 11.25f, 0.0001f);
    EXPECT_NEAR(enteringWater.at("rightarm").rotation.z, -287.2f, 0.0001f);
    EXPECT_NEAR(enteringWater.at("rightleg").rotation.x, 4.3f, 0.0001f);
    swimmer.flags = 0;
    EXPECT_NEAR(bedrock::PlayerPose(transition, 0, false).at("head").rotation.x, 30, 0.0001f)
        << "the swimmer looks ahead again as the body returns upright";
    swimmer.crawling = true;
    transition.swimAmount = 0;
    transition.limbSwing = 10.5f;
    const auto startingCrawl = bedrock::PlayerPose(transition, 0, false);
    EXPECT_NEAR(startingCrawl.at("root").rotation.x, 0, 0.0001f)
        << "crawl starts the distance-driven arm stroke before the first full tick";
    EXPECT_NEAR(startingCrawl.at("rightarm").rotation.z, -287.2f, 0.0001f);
}

TEST_F(BedrockAnimationTest, SwimmingPose) {
    using namespace std::chrono_literals;
    c.limbAmount = 0;
    player.mainHand = "minecraft:apple";
    c.swimAmount = 1;
    c.pitch = 30;
    EXPECT_NEAR(pose().at("root").rotation.x, 120, 0.0001f) << "swim follows pitch";
    c.life = 21;
    c.swimTime = 0.7f;
    EXPECT_NEAR(pose().at("rightarm").rotation.z, -287.2f, 0.0001f) << "stroke follows swim time";
    c.swimTime += 1.3f;
    EXPECT_NEAR(pose().at("rightarm").rotation.z, -287.2f, 0.0001f) << "stroke repeats";
    player.crawling = true;
    const auto crawling = pose();
    c.life += 0.5f;
    c.swimTime += 0.5f;
    EXPECT_NEAR(crawling.at("root").rotation.x, 90, 0.0001f) << "crawl follows distance and stays level";
    EXPECT_EQ(crawling.at("leftarm").rotation, pose().at("leftarm").rotation);
}

TEST_F(BedrockAnimationTest, FirstPersonFists) {
    using namespace std::chrono_literals;

    for (bool slim : {false, true}) {
        for (int frame = 0; frame <= 20; ++frame) {
            const float swing = frame / 20.0f;
            const auto arm = bedrock::ArmTransform(swing, 0, false, slim);
            const auto right = arm * glm::vec4(-1, 10, 0, 1);
            const auto left = bedrock::ArmTransform(swing, 0, true, slim) * glm::vec4(1, 10, 0, 1);
            EXPECT_NEAR(right.x, -left.x, 0.0001f) << "first-person fists mirror in front of camera";
            EXPECT_NEAR(right.y, left.y, 0.0001f);
            EXPECT_NEAR(right.z, left.z, 0.0001f);
            EXPECT_LT(right.z, 0);
        }
    }
}

TEST_F(BedrockAnimationTest, ItemSwing) {
    using namespace std::chrono_literals;
    const auto mirrored = pose(0.25f, true);
    const auto rest = bedrock::ItemTransform(0, 0, false);
    const auto strike = bedrock::ItemTransform(0.25f, 0, false);
    EXPECT_NEAR(strike[3].x, 0.16f, 0.0001f)
        << "held item reaches maximum inward travel a quarter into the swing";
    EXPECT_NEAR(strike[3].y, -0.52f, 0.0001f);
    EXPECT_NEAR(strike[3].z, -0.861421f, 0.0001f);
    EXPECT_NEAR(strike[1].x, -0.602609f, 0.0001f) << "sword sweeps diagonally in the model grip frame";
    EXPECT_NEAR(strike[1].y, 0.163176f, 0.0001f);
    EXPECT_NEAR(strike[1].z, -0.781176f, 0.0001f);
    const auto mirror = glm::scale(glm::mat4(1), glm::vec3(-1, 1, 1));
    for (int frame = 0; frame <= 100; ++frame) {
        const float swing = frame / 100.0f;
        const auto item = bedrock::ItemTransform(swing, 0, false);
        const auto left = bedrock::ItemTransform(swing, 0, true);
        EXPECT_GE(item[3].y, -0.7201f) << "item stays within the vertical swing arc";
        EXPECT_LE(item[3].y, -0.3199f);
        const auto mirrored = mirror * item * mirror;
        for (int column = 0; column < 4; ++column)
            EXPECT_LT(glm::length(mirrored[column] - left[column]), 0.0001f)
                << "mirror item travel and rotation";
    }
    EXPECT_EQ(bedrock::ItemTransform(1, 0, false), rest) << "item swing returns to rest";
    EXPECT_NEAR(bedrock::ItemTransform(0, 1, false)[3].y, -1.12f, 0.0001f) << "equip lowers the item by 0.6";
    EXPECT_EQ(bedrock::ArmWalk(1.0f, 0, false), glm::vec3(0)) << "idle hand has no step displacement";
}
