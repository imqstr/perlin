#include "client/systems/entity/BedrockAnimation.hpp"
#include "client/systems/model/EntityScale.hpp"
#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/camera/CameraEffects.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>

using namespace perlin::entity;

namespace {
    void Check(bool ok, const char* message) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", message);
            std::exit(1);
        }
    }

    bool Close(float a, float b) {
        return std::abs(a - b) < 0.0001f;
    }
}

int main() {
    Check(bedrock::UsePlayerPose(true, false, true), "standard Bedrock player skips pack controllers");
    Check(bedrock::UsePlayerPose(false, false, true),
          "the toggle also bypasses pack controllers for custom rigs");
    Check(!bedrock::UsePlayerPose(true, false, false), "Java remains the default");
    perlin::anim::gThirdPersonStyle.store(2);
    Check(bedrock::UsePlayerPose(true, false, false) && !bedrock::UsePlayerPose(false, false, false),
          "the plugin override alone keeps the existing custom rig behavior");
    perlin::anim::gThirdPersonStyle.store(0);
    perlin::anim::gFirstPersonStyle.store(1);
    Check(!bedrock::UsePlayerPose(true, true, true) && bedrock::UsePlayerPose(true, false, true),
          "first-person override leaves third person alone");
    perlin::anim::gFirstPersonStyle.store(0);

    {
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
                    worn->Skin(layer, pose, wings, actual);
                    Check(actual == expected, "unmasked armor transforms match named attachments and elytra");
                }
            }
        }
    }

    Entity itemUser;
    itemUser.mainHand = "minecraft:stick";
    for (const char* item :
         {"minecraft:bow", "minecraft:crossbow", "minecraft:trident", "minecraft:spyglass",
          "minecraft:goat_horn", "minecraft:brush", "minecraft:apple", "minecraft:diamond_spear"}) {
        itemUser.offHand = item;
        Check(bedrock::RemoteUseOffhand(itemUser, true) && !bedrock::RemoteUseOffhand(itemUser, false),
              "remote held-item poses can use the offhand with Bedrock offhand parity");
    }
    itemUser.mainHand = "minecraft:bow";
    Check(!bedrock::RemoteUseOffhand(itemUser, true), "an active main-hand item takes precedence");
    const bedrock::HeldItemUse remoteUse{7.5f, true};
    Check(remoteUse.TicksFor(false) == 7.5f && remoteUse.TicksFor(true) < 0 &&
              bedrock::HeldItemUse{}.TicksFor(true) < 0,
          "held-item rendering uses the pose's fractional ticks only for the active hand");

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
    Check(render.NumberVariable("is_first_person") == 1 && render.NumberVariable("is_paperdoll") == 0 &&
              render.NumberVariable("attack_time") == 0.25 && render.NumberVariable("map_face_icon") == 0 &&
              render.NumberVariable("pack_state") == 0,
          "native rendering starts with live view variables and ignores the entity's Molang overrides");
    Check(render.NumberVariable("two_handed_map") == 1 && render.NumberVariable("helmet_layer_visible") == 1,
          "the native render scope shows the appropriate hands and head layer");
    {
        using namespace perlin::molang;
        auto expression = Expr::Parse("v.attack_time + v.particle_age + v.two_handed_map");
        Check(expression && expression->Number(render) == 1.25, "compiled native defaults");
        render.variables["attack_time"] = Value::Num(4);
        Check(expression->Number(render) == 5 && render.ReadVariable("attack_time").n == 4,
              "pack writes override the native defaults");
        VariableTable base{{"attack_time", Value::Num(7)}, {"particle_age", Value::Num(2)}};
        Scope particle;
        particle.parent = &base;
        Check(expression->Number(particle) == 9,
              "particle scopes read emitter variables through the parent table");
    }
    renderPlayer.offHand = "minecraft:photo_item";
    renderPlayer.armor[0] = "minecraft:iron_helmet";
    view.using_ = true;
    view.usedTicks = 5;
    view.maxUseTicks = 20;
    render = bedrock::PlayerRenderScope(view, 0, true);
    Check(render.NumberVariable("is_paperdoll") == 1 && render.NumberVariable("offhand_map_or_photo") == 1 &&
              render.NumberVariable("two_handed_map") == 0 &&
              render.NumberVariable("helmet_layer_visible") == 0 &&
              render.NumberVariable("item_use_normalized") == 0.75,
          "the native render scope follows current equipment and use progress");
    view.useOffhand = true;
    Check(bedrock::PlayerRenderScope(view, 0, false).NumberVariable("item_use_normalized") == 0,
          "offhand use does not raise the main-hand render progress");

    Check(Close(bedrock::CapeFlapAmount({}, 0), 6.0f / 126), "an idle cape keeps its resting tilt");
    Check(Close(bedrock::CapeFlapAmount({0, 0, -0.5f}, 0), 31.0f / 126) &&
              Close(bedrock::CapeFlapAmount({0, 0, -0.5f}, 180), 6.0f / 126) &&
              Close(bedrock::CapeFlapAmount({-0.5f, 0, 0}, 0), 6.0f / 126),
          "the cape lifts when its lag trails behind the body");
    Check(Close(bedrock::CapeFlapAmount({0.4f, 0, -0.4f}, 45), 46.0f / 126),
          "diagonal cape lag uses both horizontal axes");
    Check(bedrock::CapeFlapAmount({0, -1, 0}, 0) == 0 &&
              Close(bedrock::CapeFlapAmount({0, 0.25f, 0}, 0), 16.0f / 126) &&
              Close(bedrock::CapeFlapAmount({0, 0, -8}, 0), 96.0f / 126) &&
              bedrock::CapeFlapAmount({0, 2, -8}, 0) == 1,
          "vertical cape lift and the horizontal and combined caps follow Bedrock");

    Check(Close(bedrock::GlidingRotation(0.25f, 30, 0, {0, 1}).pitch, -30) &&
              Close(bedrock::GlidingRotation(0.5f, 30, 0, {0, 1}).pitch, -120) &&
              Close(bedrock::GlidingRotation(1, -30, 0, {0, 1}).pitch, -60),
          "Bedrock flight pitch eases in for ten ticks and then follows the player's aim");
    Check(bedrock::GlidingRotation(1, 0, 0, {0.06f, 1}).bank == 0 &&
              Close(bedrock::GlidingRotation(1, 0, 0, {1, 1}).bank, 45) &&
              Close(bedrock::GlidingRotation(1, 0, 0, {-1, 1}).bank, -45),
          "flight banks towards the travel direction after the sideways velocity threshold");
    const float steepBank = glm::degrees(std::acos(std::cos(glm::radians(60.0f)) / std::sqrt(2.0f)));
    Check(std::abs(bedrock::GlidingRotation(1, 60, 0, {1, 1}).bank - steepBank) < 0.01f &&
              Close(bedrock::GlidingRotation(1, 0, 90, {-1, 1}).bank, 45),
          "flight bank uses both the yaw and the horizontal projection of the player's look");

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
    Check(liftWing.position == restedWing.position && Close(halfwayWing.position.x, 3.25f) &&
              Close(halfwayWing.rotation.z, -51.5f) && Close(openWing.rotation.z, -90),
          "elytra unfold with the Bedrock hundred-millisecond transition");
    Check(Close(sampleWings(1.16, {0, -1}).rotation.z, -15), "elytra narrow in a vertical dive");
    flyer.SetFlag(flag::Swimming);
    flightView.swimAmount = 0.5f;
    const auto interruptedWing = sampleWings(1.17);
    flyer.flags &= ~flag::Gliding;
    const auto swimWing = sampleWings(1.27);
    Check(Close(interruptedWing.rotation.z, -15) && Close(swimWing.rotation.x, 7.5f) &&
              Close(swimWing.position.x, 5),
          "elytra blend from their current angle when swimming interrupts a glide");
    const auto sleepingWing = bedrock::ElytraWingPose(bedrock::ElytraMode::Sleeping, {}, 0);
    Check(sleepingWing.position == glm::vec3(5, 4, -2) && sleepingWing.rotation == glm::vec3(0, 0, -15),
          "a sleeping player's elytra lie flat against the back");

    Check(Close(bedrock::WalkStep(2, true, false) * bedrock::kWalkDistanceScale, 1.2f), "grounded distance");
    Entity walker;
    Check(Close(bedrock::PlayerBodyYaw(0, 45, {0, 0}, false), 0) &&
              Close(bedrock::PlayerBodyYaw(0, 60, {0, 0}, false), 7.5f) &&
              Close(bedrock::PlayerBodyYaw(0, -130, {0, 0}, false), -73.75f),
          "the Bedrock torso turns only when a stationary player looks past 50 degrees");
    Check(Close(bedrock::PlayerBodyYaw(0, 0, {-0.03f, 0}, false), 0) &&
              Close(bedrock::PlayerBodyYaw(0, 0, {-0.2f, 0}, false), 27) &&
              Close(bedrock::PlayerBodyYaw(0, 0, {0, -0.2f}, false), -51),
          "movement drives the torso into a strafe or backstep once it exceeds the step threshold");
    Check(Close(bedrock::PlayerBodyYaw(0, 40, {-0.2f, 0}, true), 12) &&
              Close(bedrock::PlayerBodyYaw(179, -175, {0, 0}, true), -179.2f),
          "an attack turns the torso toward the actor's look direction across the yaw boundary");
    bedrock::WalkCycle gait;
    gait.Tick(walker, 0, bedrock::PlayerBodyYaw(0, 55, {0, 0}, false), false);
    Check(Close(gait.Sample(1).speed, 0.075f), "turning in place uses the Bedrock torso's actual turn");
    gait.Reset(0);
    gait.Tick(walker, 0.1f, 90, false);
    Check(Close(gait.Sample(0).distance, 0) && Close(gait.Sample(0.5f).distance, 0.08f) &&
              Close(gait.Sample(0.5f).speed, 0.08f) && Close(gait.Sample(1).speed, 0.16f),
          "walk speed and phase interpolate between Bedrock ticks and ignore turn while moving");
    gait.Tick(walker, 0.3f, 0, false);
    Check(Close(gait.Sample(1).speed, 0.496f) && Close(gait.Sample(1).distance, 0.656f),
          "faster travel caps the input to the walk cycle at 0.4 per tick");
    gait.Tick(walker, 0, -6, false);
    Check(Close(gait.Sample(1).speed, 0.4176f), "turning in place adds a limb step even when not moving");
    gait.Tick(walker, 0, 0, false);
    Check(Close(gait.Sample(1).speed, 0.25056f), "walking momentum fades when the player stops");

    gait.Reset(0);
    walker.onGround = false;
    walker.jumpGait = true;
    walker.jumpSerial = 1;
    gait.Reset(walker.jumpSerial);
    gait.Tick(walker, 0.3f, 0, false);
    Check(Close(gait.Sample(1).speed, 0.14f), "reopening the view mid-jump preserves the airborne gait");
    for (int jump = 0; jump < 3; ++jump) {
        walker.onGround = true;
        gait.Tick(walker, 0.3f, 0, false);
        const auto landing = gait.Sample(1);
        walker.onGround = false;
        gait.Tick(walker, 0.3f, 0, false);
        Check(Close(gait.Sample(0).speed, landing.speed) &&
                  Close(gait.Sample(0).distance, landing.distance) &&
                  Close(gait.Sample(1).speed, landing.speed * 0.6f + 0.14f),
              "chained sprint jumps interpolate from landing without restarting the stride");
    }
    walker.jumpGait = false;
    walker.onGround = true;
    gait.Reset(0);
    gait.Tick(walker, 0.1f, 0, false);
    walker.onGround = false;
    gait.Tick(walker, 0.2f, 0, false);
    Check(Close(gait.Sample(1).speed, 0.208f), "a pending jump reduces the gait input once airborne");
    walker.onGround = true;
    gait.Tick(walker, 0.2f, 0, false);
    Check(Close(gait.Sample(1).speed, 0.4448f), "landing restores the grounded gait input");
    walker.SetFlag(flag::Onfire);
    gait.Tick(walker, 0.2f, 0, true);
    Check(Close(gait.Sample(1).speed, 0.74688f), "fire and damage share the same gait boost");
    const float finalStep = gait.Sample(1).distance;
    walker.vehicleUid = 12;
    gait.Tick(walker, 0.2f, 90, false);
    Check(Close(gait.Sample(1).distance, finalStep) && Close(gait.Sample(0.5f).speed, 0),
          "a passenger holds its walk phase while the vehicle moves");
    Check(bedrock::WalkStep(2, false, false) == 0 && bedrock::WalkStep(2, true, true) == 0 &&
              bedrock::WalkStep(9, true, false) == 0,
          "air travel, sneaking and teleports do not advance the walk phase");
    Entity sleeper;
    sleeper.sleeping = true;
    QueryContext sleepingView;
    sleepingView.e = &sleeper;
    const glm::vec3 bedDirections[] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}};
    for (int dir = 0; dir < 4; ++dir) {
        sleeper.bedDirection = dir;
        for (const float yaw : {0.0f, 73.0f}) {
            sleepingView.bodyYaw = yaw;
            const auto pose = bedrock::PlayerPose(sleepingView, 0, false, false);
            const auto& root = pose.at("root");
            auto world = glm::rotate(glm::mat4(1), glm::radians(-yaw), glm::vec3(0, 1, 0));
            world = glm::scale(world, glm::vec3(1, 1, -1));
            world = glm::translate(world, root.position) * perlin::attachable::EulerZYX(root.rotation);
            const auto neck = world * glm::vec4(0, 24, 0, 1);
            const auto feet = world * glm::vec4(0, 0, 0, 1);
            Check(
                glm::length(glm::vec3(neck)) < 0.0001f &&
                    glm::length(glm::vec3(feet) + bedDirections[dir] * 24.0f) < 0.0001f,
                "sleeping keeps the neck over the head of the bed as the body faces each cardinal direction");
            Check(pose.at("head").rotation == glm::vec3(30, 0, 0),
                  "the sleeping head tilt uses the bed pose instead of the look direction");
        }
    }
    const auto anchor = bedrock::SleepingAnchor({-2, 64, 5}, false);
    const auto straw = bedrock::SleepingAnchor({-2, 64, 5}, true);
    Check(anchor.x == -1.5 && anchor.z == 5.5 && Close(static_cast<float>(anchor.y - 64), 0.7140625f) &&
              Close(static_cast<float>(anchor.y - straw.y), 5.0f / 16),
          "bed and straw bed use their native sleeping heights above the block");
    sleeper.javaEdition = true;
    Check(!bedrock::PlayerPose(sleepingView, 0, false, false).contains("root"),
          "Java actors retain their existing sleeping pose");
    sleeper.javaEdition = false;
    sleeper.bedDirection = -1;
    Check(!bedrock::PlayerPose(sleepingView, 0, false, false).contains("root"),
          "the Bedrock sleep transform requires direction data from the native view");

    const glm::ivec3 testBed{2, 64, -3};
    const auto enterBed = bedrock::SleepingCamera(testBed, 0, false, 0);
    const auto halfway = bedrock::SleepingCamera(testBed, 0, false, 2.5f);
    const auto restingCamera = bedrock::SleepingCamera(testBed, 0, false, 5);
    Check(Close(enterBed.pitch, 40) && Close(halfway.pitch, 20) && Close(restingCamera.pitch, 0),
          "the sleep camera levels out over five seconds");
    Check(Close(bedrock::SleepingCamera(testBed, 0, false, 1.25f).pitch, 37.5f) &&
              Close(bedrock::SleepingCamera(testBed, 0, false, 3.75f).pitch, 2.5f),
          "the sleep camera uses cubic easing in both halves");
    for (int dir = 0; dir < 4; ++dir) {
        const auto sleepingCamera = bedrock::SleepingCamera(testBed, dir, false, 10);
        const glm::vec3 expected =
            glm::vec3(testBed) + glm::vec3(0.5f, 0.90625f + 0.65f, 0.5f) + bedDirections[dir] * 0.8f;
        const float yaw = glm::radians(sleepingCamera.yaw);
        Check(glm::length(sleepingCamera.position - expected) < 0.0001f &&
                  glm::length(glm::vec3(std::cos(yaw), 0, std::sin(yaw)) + bedDirections[dir]) < 0.0001f,
              "the sleeping view settles beyond the pillow and faces the bed in all four directions");
    }
    Check(
        Close(restingCamera.position.y - bedrock::SleepingCamera(testBed, 0, true, 5).position.y, 5.0f / 16),
        "the straw bed lowers the camera by the same height difference as the model");
    Check(bedrock::SleepingFade(0) == 0 && Close(bedrock::SleepingFade(2.5f), 0.4315f) &&
              Close(bedrock::SleepingFade(5), 0.863f) && Close(bedrock::SleepingFade(5.25f), 0.4315f) &&
              bedrock::SleepingFade(5.5f) == 0,
          "the sleep tint fades in for five seconds and clears in half a second");

    Check(Close(bedrock::CameraBobAmount(0, 0.3f, true), 0.008f), "camera bob caps step speed");
    Check(Close(bedrock::CameraBobAmount(0, 0.05f, true), 0.004f), "camera bob uses low step speed");
    Check(Close(bedrock::CameraBobAmount(0.1f, 0.3f, false), 0.092f), "camera bob decays in the air");
    Check(bedrock::CameraBob(0.5f, 0, 25) == glm::mat4(1), "stationary camera has no walk transform");
    Check(Close(bedrock::CameraBob(0, 0.1f, 0)[3].y, 0.105f), "camera vertical step");
    const auto cameraStep = bedrock::CameraBob(0.5f, 0.1f, 0);
    Check(Close(cameraStep[3].x, -0.0234f) && Close(cameraStep[3].y, 0) &&
              Close(cameraStep[0].y, -std::sin(glm::radians(0.18f))),
          "camera lateral step and roll");
    Check(Close(bedrock::CameraBob(0, 0.1f, 30)[3].z, -0.0525f), "camera offset follows pitch");
    Check(bedrock::CameraBob(70000.5f, 0.1f, 0) == cameraStep, "camera phase wraps before index overflow");

    const glm::vec2 swap(0.6f, 0.4f);
    Check(bedrock::FirstPersonSwapOffsets(swap, "minecraft:stick", false) == swap &&
              bedrock::FirstPersonSwapOffsets(swap, "minecraft:stick", true) == swap,
          "ordinary Bedrock items follow their hand's equip height");
    Check(bedrock::FirstPersonSwapOffsets(swap, "minecraft:filled_map", false) == glm::vec2(0.6f, 0) &&
              bedrock::FirstPersonSwapOffsets(swap, "minecraft:shield", false) == glm::vec2(0.6f, 0),
          "the normal Bedrock swap keeps an offhand map or shield in place");
    Check(bedrock::FirstPersonSwapOffsets(swap, "minecraft:shield", true) == glm::vec2(0, 0.4f) &&
              bedrock::FirstPersonSwapOffsets(swap, "minecraft:filled_map", true) == swap,
          "blocking with an offhand shield holds the main hand at its current stance");

    const auto fullMap = bedrock::FirstPersonMapPose(65, 0, 0, true, false, false);
    const auto loweredMap = bedrock::FirstPersonMapPose(0, 0, 0, true, false, false);
    const auto sideMap = bedrock::FirstPersonMapPose(65, 0, 0, false, false, false);
    const auto otherMap = bedrock::FirstPersonMapPose(65, 0, 0, false, true, false);
    Check(Close(fullMap.paper[3].x, 0) && fullMap.paper[3].y > loweredMap.paper[3].y &&
              Close(fullMap.paper[1].z, 0) && loweredMap.paper[1].z < -0.5f,
          "looking down lifts and straightens the two-handed map");
    Check(glm::length(glm::vec3(fullMap.paper[0])) > glm::length(glm::vec3(sideMap.paper[0])) &&
              Close(sideMap.paper[3].x, -otherMap.paper[3].x) && sideMap.paper[0] == otherMap.paper[0],
          "one-handed maps shrink and move to either side without reversing the terrain");
    const auto swingingMap = bedrock::FirstPersonMapPose(65, 0.25f, 0, true, false, false);
    const auto swappingMap = bedrock::FirstPersonMapPose(65, 0, 1, true, false, false);
    Check(swingingMap.paper[3].x < fullMap.paper[3].x && swingingMap.rightArm != fullMap.rightArm &&
              swappingMap.paper[3].y < fullMap.paper[3].y && swappingMap.leftArm[3].y < fullMap.leftArm[3].y,
          "the map and hands follow attacks and equipment changes");

    const auto consume = [](float elapsed, float duration, bool left = false, float width = 16.0f / 9.0f) {
        return bedrock::FirstPersonConsumeTransform(elapsed, duration, 0, width, left);
    };
    const auto consumeRest = consume(0, 32);
    const auto earlyBite = consume(4, 32);
    const auto fastFood = consume(4, 16);
    const auto regularBite = consume(12, 32);
    const auto openMouth = consume(14, 32);
    const auto otherHandBite = consume(12, 32, true);
    Check(Close(consumeRest[3].x, 0.56f) && Close(consumeRest[3].y, -0.52f) &&
              Close(consumeRest[3].z, -0.72f) && std::abs(earlyBite[3].x) < consumeRest[3].x,
          "the consumable moves from the resting hand toward the center");
    Check(fastFood[3].y > earlyBite[3].y && regularBite[3].y - openMouth[3].y > 0.09f &&
              Close(consume(16, 32)[3].y, regularBite[3].y),
          "short use durations start bobbing sooner and bites repeat every four ticks");
    const glm::vec4 sample(0.25f, 0.5f, 0, 1);
    const auto rightBite = regularBite * sample;
    const auto leftBite = otherHandBite * sample;
    Check(Close(rightBite.x, -leftBite.x) && Close(rightBite.y, leftBite.y) &&
              Close(rightBite.z, leftBite.z) && consume(12, 32, false, 21.0f / 9.0f)[3].y < regularBite[3].y,
          "the eating pose mirrors horizontally and drops on ultrawide screens");

    const glm::vec4 bell(0.25f, 13.0f / 16, 0.5f, 1);
    const auto rightHornBell = bedrock::FirstPersonGoatHornTransform(0, false) * bell;
    const auto leftHornBell = bedrock::FirstPersonGoatHornTransform(0, true) * bell;
    Check(rightHornBell.z < 0 && rightHornBell.y > 0 && rightHornBell.x < 0 &&
              Close(rightHornBell.x, -leftHornBell.x) && Close(rightHornBell.y, leftHornBell.y) &&
              Close(rightHornBell.z, leftHornBell.z),
          "the raised horn reaches across the camera and mirrors with the hand");
    const auto loweredHorn = bedrock::FirstPersonGoatHornTransform(1, false) * bell;
    Check(loweredHorn.y < rightHornBell.y, "the horn follows the equipment transition");

    const auto core = bedrock::HeavyCoreAttachmentTransform(false);
    const auto leftCore = bedrock::HeavyCoreAttachmentTransform(true);
    Check(core[3] == glm::vec4(-1, 0, -2, 1) && leftCore[3] == glm::vec4(1, 0, -2, 1) &&
              glm::mat3(core) == glm::mat3(0.7f) && glm::mat3(leftCore) == glm::mat3(core),
          "the Bedrock heavy core scales down and its wrist offset mirrors with the main hand");

    const auto brushRest = bedrock::BrushGrip(-1, false);
    const auto brushFirstStroke = bedrock::BrushGrip(3, false);
    const auto brushSecondStroke = bedrock::BrushGrip(7, false);
    Check(brushRest.scale == glm::vec3(1.5f) &&
              Close(brushFirstStroke.position.z - brushRest.position.z, -3) &&
              Close(brushSecondStroke.position.z - brushRest.position.z, 3) &&
              bedrock::BrushGrip(5, false).rotation == brushRest.rotation &&
              bedrock::BrushGrip(13, false).rotation == brushFirstStroke.rotation,
          "the Bedrock brush alternates two strokes every ten ticks");
    const glm::vec4 handle = bedrock::BrushSpriteTransform(false) * glm::vec4(0.27f, 0.27f, 0.5f, 1);
    const glm::vec3 brushWrist =
        brushRest.position +
        glm::mat3(perlin::attachable::EulerZYX(brushRest.rotation)) * (brushRest.scale * glm::vec3(handle));
    Check(glm::length(brushWrist) < 0.0001f, "the resting brush handle lines up with the wrist");
    const auto brushRight = bedrock::FirstPersonBrushTransform(3, 0, 0, false);
    const auto brushLeft = bedrock::FirstPersonBrushTransform(3, 0, 0, true);
    Check(brushRight != bedrock::FirstPersonBrushTransform(7, 0, 0, false) &&
              Close(brushRight[3].x, -brushLeft[3].x) && Close(brushRight[3].y, brushLeft[3].y),
          "both first-person brush strokes mirror across the camera");

    const auto spyglass = bedrock::FirstPersonSpyglassTransform(0, 0, false, false, 0);
    const auto otherHand = bedrock::FirstPersonSpyglassTransform(0, 0, true, false, 0);
    Check(Close(spyglass[3].x, -otherHand[3].x) && Close(spyglass[3].z, otherHand[3].z),
          "the spyglass grip mirrors for a left-handed first-person view");
    Check(bedrock::FirstPersonSpyglassTransform(0.25f, 0, false, false, 0) != spyglass &&
              bedrock::FirstPersonSpyglassTransform(0, 1, false, false, 0)[3].y < spyglass[3].y,
          "the spyglass follows first-person swings and equipment changes");
    const auto handScope = bedrock::SpyglassAttachmentTransform(false, false);
    const auto eyeScope = bedrock::SpyglassAttachmentTransform(true, false);
    const auto otherEye = bedrock::SpyglassAttachmentTransform(true, true);
    Check(Close(handScope[3].y, -2) && Close(eyeScope[3].y, 3) && Close(eyeScope[3].x, -otherEye[3].x),
          "the scoping pose attaches at eye height and mirrors for the other eye");
    const auto lens = eyeScope * glm::vec4(-11.1f, 1, 1, 1);
    Check(lens.z < eyeScope[3].z, "the barrel extends forward from the head");

    Check(bedrock::ShieldBlocksInHand("minecraft:shield", "", true) &&
              bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", false) &&
              !bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", true),
          "the offhand shield takes priority when the player has two");
    Check(bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", true, true) &&
              !bedrock::ShieldBlocksInHand("minecraft:shield", "minecraft:shield", false, true),
          "offhand parity can select the main-hand shield");
    const auto shieldGrip = [](bool main, bool left, float ticks, bool drawing = false) {
        return bedrock::FirstPersonShieldTransform(main, left, false, 0, 0, ticks, drawing, 0);
    };
    for (const bool main : {false, true}) {
        const auto start = shieldGrip(main, !main, 0);
        const auto raised = shieldGrip(main, !main, 2);
        Check(start != raised && raised == shieldGrip(main, !main, 6),
              "shield raise reaches its held pose after two ticks");
        Check(Close(raised[3].x, -shieldGrip(main, main, 2)[3].x),
              "the first-person shield mirrors for left-handed players");
        const auto top = shieldGrip(main, !main, -1) * glm::vec4(0, 23, -4, 1);
        Check(top.z < 0 && std::abs(top.y / top.z) < std::tan(glm::radians(35.0f)),
              "the resting shield plate is visible in the hand camera");
    }
    Check(shieldGrip(false, true, -1)[3].z < 0 && shieldGrip(false, true, -1, true)[3].z > 0,
          "drawing the bow moves the offhand shield out of view");

    const auto dive = bedrock::RiptideTransform(30, 0);
    Check(Close(dive[1].y, -0.5f) && Close(dive[1].z, -std::sqrt(3.0f) / 2),
          "Riptide tilts the body along the look pitch");
    const auto spin = bedrock::RiptideTransform(0, 1.2);
    const auto laterSpin = bedrock::RiptideTransform(0, 25.2);
    Check(Close(spin[0].y, -1) && Close(spin[1].z, -1) && Close(laterSpin[0].y, spin[0].y),
          "Riptide spins around the tilted body at 75 degrees per tick, including fractional ticks");
    const auto effect = bedrock::RiptideEffect(0);
    const auto turningEffect = bedrock::RiptideEffect(1);
    Check(effect.size() == 12 && Close(effect[0].p[0].x, 6) && Close(effect[6].p[0].x, 12) &&
              Close(effect[0].p[0].y, 31.2f) && Close(effect[6].p[0].y, 24),
          "the textured Riptide shells have separate scales and offsets");
    Check(Close(turningEffect[0].n.z, std::sin(glm::radians(50.0f))) &&
              Close(turningEffect[6].n.z, std::sin(glm::radians(55.0f))),
          "the two shells spin at separate rates");

    Entity riptidePlayer;
    riptidePlayer.mainHand = "minecraft:trident";
    riptidePlayer.SetFlag(flag::SpinAttack);
    QueryContext riptide;
    riptide.e = &riptidePlayer;
    riptide.limbAmount = 1;
    const auto riptidePose = bedrock::PlayerPose(riptide, 0, false, false);
    Check(riptidePose.at("leftarm").rotation == glm::vec3(-45, 0, 0) &&
              riptidePose.at("rightarm").rotation == glm::vec3(45, 0, 0) &&
              riptidePose.at("leftleg").rotation == glm::vec3(45, -0.1f, -0.1f) &&
              riptidePose.at("rightleg").rotation == glm::vec3(-45, 0.1f, 0.1f),
          "Riptide replaces walking and holding rotations with the spin pose");
    riptidePlayer.javaEdition = true;
    Check(bedrock::PlayerPose(riptide, 0, false, false).at("rightarm").rotation != glm::vec3(45, 0, 0),
          "the Bedrock spin pose does not apply to a Java actor");

    const auto tridentGrip = [](float ticks, bool left, bool riptide, double life) {
        return bedrock::FirstPersonTridentTransform(ticks, 0, 0, left, false, riptide, 0, life);
    };
    Check(tridentGrip(-1, false, false, 0) != tridentGrip(0, false, false, 0) &&
              tridentGrip(2.5f, false, false, 0) != tridentGrip(10, false, false, 0),
          "the trident lifts and then settles as charge builds");
    Check(tridentGrip(9, false, false, 0) == tridentGrip(9, false, false, 1) &&
              tridentGrip(10, false, false, 0) != tridentGrip(10, false, false, 1) &&
              tridentGrip(10, false, false, 0) == tridentGrip(20, false, false, 0),
          "the trident only starts shaking at full charge");
    Check(tridentGrip(-1, false, true, 0) == tridentGrip(10, false, true, 1) &&
              tridentGrip(-1, false, true, 0) != tridentGrip(-1, false, false, 0),
          "Riptide overrides the idle and charge grips");
    Check(Close(tridentGrip(5, false, false, 0)[3].x, -tridentGrip(5, true, false, 0)[3].x) &&
              Close(bedrock::TridentAttachmentTransform(true, false)[3].x,
                    -bedrock::TridentAttachmentTransform(true, true)[3].x),
          "first- and third-person trident grips mirror for the other hand");
    Check(bedrock::TridentAttachmentTransform(true, false) !=
              bedrock::TridentAttachmentTransform(false, false),
          "the trident lifts above the shoulder in third person");

    Check(bedrock::BowFrame(-1) == 0 && bedrock::BowFrame(0) == 1, "bow enters its first draw frame");
    Check(bedrock::BowFrame(8.99f) == 1 && bedrock::BowFrame(9) == 2,
          "bow second draw frame starts on tick nine");
    Check(bedrock::BowFrame(14.99f) == 2 && bedrock::BowFrame(15) == 3 && bedrock::BowFrame(72000) == 3,
          "bow third draw frame starts on tick fifteen and holds while charging");
    const auto bowGrip = [](float ticks, bool left, double life) {
        return bedrock::FirstPersonBowTransform(ticks, 0, 0, left, false, 0, life);
    };
    Check(bowGrip(-1, false, 0) != bowGrip(0, false, 0), "bow draw changes both the grip and texture");
    Check(bowGrip(9, false, 0) == bowGrip(9, false, 1) && bowGrip(10, false, 0) != bowGrip(10, false, 1),
          "bow starts its first-person hand shake after ten ticks");
    Check(Close(bowGrip(6, false, 0)[3].x, -bowGrip(6, true, 0)[3].x), "bow grip mirrors around the camera");

    perlin::CrossbowState crossbow;
    Check(bedrock::CrossbowChargeTicks(0) == 25 && bedrock::CrossbowChargeTicks(3) == 10,
          "Quick Charge reduces the Bedrock draw duration by five ticks per level");
    Check(bedrock::CrossbowChargeTicks(10) == 1, "over-levelled enchantments keep a valid draw duration");
    Check(bedrock::CrossbowFrame(crossbow, -1) == -1, "idle unloaded crossbow uses its standby texture");
    const int firstTick[] = {0, 7, 13, 17, 22};
    for (int frame = 0; frame < 5; ++frame) {
        Check(bedrock::CrossbowFrame(crossbow, static_cast<float>(firstTick[frame])) == frame,
              "Bedrock crossbow switches to each of its five draw frames");
        if (frame > 0)
            Check(bedrock::CrossbowFrame(crossbow, static_cast<float>(firstTick[frame]) - 0.1f) == frame - 1,
                  "Bedrock crossbow frame selection samples whole ticks");
    }
    Check(bedrock::JavaCrossbowItem(crossbow, -1) == "minecraft:crossbow" &&
              bedrock::JavaCrossbowItem(crossbow, 0) == "minecraft:crossbow_pulling_0" &&
              bedrock::JavaCrossbowItem(crossbow, 14) == "minecraft:crossbow_pulling_0" &&
              bedrock::JavaCrossbowItem(crossbow, 15) == "minecraft:crossbow_pulling_1" &&
              bedrock::JavaCrossbowItem(crossbow, 25) == "minecraft:crossbow_pulling_2",
          "the Java style draws the crossbow in three stages");
    crossbow.quickCharge = 3;
    Check(bedrock::CrossbowFrame(crossbow, 9.0f) == 4, "Quick Charge speeds up the draw frames");
    Check(bedrock::JavaCrossbowItem(crossbow, 6) == "minecraft:crossbow_pulling_1" &&
              bedrock::JavaCrossbowItem(crossbow, 10) == "minecraft:crossbow_pulling_2",
          "Quick Charge reaches every stage of the Java style too");
    Check(!bedrock::CrossbowAwaitsLoad(crossbow, 8) && bedrock::CrossbowAwaitsLoad(crossbow, 10) &&
              bedrock::CrossbowAwaitsLoad(crossbow, 19) && !bedrock::CrossbowAwaitsLoad(crossbow, 20),
          "only a finished draw waits for the server, for half a second at most");
    crossbow.projectile = perlin::CrossbowState::Projectile::Arrow;
    Check(bedrock::CrossbowFrame(crossbow, -1) == 4, "loaded arrow selects frame four");
    Check(bedrock::JavaCrossbowItem(crossbow, -1) == "minecraft:crossbow_arrow" &&
              bedrock::JavaCrossbowItem(crossbow, 3) == "minecraft:crossbow_arrow",
          "the Java style shows the loaded arrow, even with the button held");
    Check(!bedrock::CrossbowAwaitsLoad(crossbow, 10), "a loaded crossbow has nothing left to wait for");
    crossbow.projectile = perlin::CrossbowState::Projectile::Rocket;
    Check(bedrock::CrossbowFrame(crossbow, -1) == 5, "loaded rocket selects frame five");
    Check(bedrock::JavaCrossbowItem(crossbow, -1) == "minecraft:crossbow_firework",
          "the Java style shows the loaded rocket");
    const auto crossbowPose = [](const perlin::CrossbowState& state, float useTicks, bool left = false) {
        return bedrock::FirstPersonCrossbowPose(state, useTicks, 0, 0, left, false, 0, 0);
    };
    const auto draw = crossbowPose({}, 6);
    const auto mirrorDraw = crossbowPose({}, 6, true);
    Check(draw.supportArm.has_value() && mirrorDraw.supportArm.has_value(),
          "the second arm grips the crossbow during its draw");
    Check(Close((*draw.supportArm)[3].x, -(*mirrorDraw.supportArm)[3].x) &&
              Close(draw.item[3].x, -mirrorDraw.item[3].x),
          "left-handed draw mirrors the loaded hand and support arm");
    Check(!crossbowPose({}, -1).supportArm && !crossbowPose({}, 25).supportArm &&
              !crossbowPose(crossbow, 6).supportArm,
          "standby, full draw and loaded crossbows use the resting first-person pose");
    perlin::CrossbowState quick;
    quick.quickCharge = 3;
    const auto quickDraw = crossbowPose(quick, 6);
    Check(quickDraw.supportArm && !Close((*draw.supportArm)[3].x, (*quickDraw.supportArm)[3].x),
          "Quick Charge advances the first-person support arm");

    Check(perlin::bedrock::BaseSwingTicks("minecraft:wooden_spear") == 13 &&
              perlin::bedrock::BaseSwingTicks("minecraft:netherite_spear") == 23 &&
              perlin::bedrock::BaseSwingTicks("minecraft:trident") == 6 &&
              !perlin::bedrock::FindSpear("example:wooden_spear"),
          "only vanilla melee spears use the material swing clock");
    for (const auto& spear : perlin::bedrock::kSpearTimings) {
        const auto stand = bedrock::SampleSpear(spear, 0, -1);
        const float duration = static_cast<float>(spear.swingTicks) / 20;
        const auto windup = bedrock::SampleSpear(spear, 0.05f / duration, -1);
        const auto jab = bedrock::SampleSpear(spear, 0.2f / duration, -1);
        const auto recovered = bedrock::SampleSpear(spear, 1, -1);
        Check(Close(windup.firstPosition.z, 0.65f) && std::abs(windup.armRotation.x - 90) < 0.02f &&
                  Close(jab.firstPosition.z, 0) && jab.armRotation.x < 0 && jab.thirdReach < 0,
              "jab pulls back and thrusts at the vanilla phase boundaries");
        Check(bedrock::SpearItemTransform(stand, 0, false) ==
                  bedrock::SpearItemTransform(recovered, 0, false),
              "recovered jab uses the idle grip");
        const auto raised = bedrock::SampleSpear(spear, 0.25f, static_cast<float>(spear.raiseTicks));
        Check(Close(raised.thirdPitch, 60) && Close(raised.firstRoll, -50) && Close(raised.thirdRoll, -90),
              "held charge takes priority over an ongoing jab");
        const auto sway =
            bedrock::SampleSpear(spear, 0, static_cast<float>(spear.raiseTicks + spear.dismountTicks));
        const auto exhausted =
            bedrock::SampleSpear(spear, 0, static_cast<float>(spear.raiseTicks + spear.damageTicks));
        Check(Close(sway.firstRoll, 40) && Close(sway.thirdRoll, 0) && Close(exhausted.thirdPitch, 0) &&
                  Close(exhausted.armRotation.x, 0),
              "charge sways after the dismount window and returns to idle after exhaustion");
        const auto right = bedrock::SpearItemTransform(windup, 0, false);
        const auto left = bedrock::SpearItemTransform(windup, 0, true);
        Check(Close(right[3].x, -left[3].x) && Close(right[3].z, left[3].z),
              "first-person spear mirrors with handedness");
    }
    using namespace std::chrono_literals;
    perlin::bedrock::SpearRecoil recoil;
    const perlin::bedrock::SpearRecoil::Time impact(1s);
    Check(recoil.Age(impact) < 0, "a charge without contact has no recoil");
    recoil.Hit(impact);
    Check(Close(bedrock::SpearRecoilOffset(recoil.Age(impact + 50ms)), 1.5f / 16),
          "kinetic recoil initially retracts the spear");
    recoil.Hit(impact + 50ms);
    Check(Close(bedrock::SpearRecoilOffset(recoil.Age(impact + 100ms)), 7.5f / 16),
          "an early repeat hit does not interrupt the recoil peak");
    Check(Close(bedrock::SpearRecoilOffset(recoil.Age(impact + 200ms)), 6.0f / 16),
          "kinetic recoil begins to extend the spear again");
    recoil.Hit(impact + 300ms);
    Check(Close(bedrock::SpearRecoilOffset(recoil.Age(impact + 600ms)), 7.5f / 16),
          "a hit in the last five ticks starts another recoil after the current one");
    Check(recoil.Age(impact + 1s) < 0 && Close(bedrock::SpearRecoilOffset(-1), 0),
          "completed recoil restores the held pose");
    const auto atRest = bedrock::SpearItemTransform({}, 0, false);
    const auto recoiled = bedrock::SpearItemTransform({}, 0, false, 7.5f / 16);
    Check(Close(glm::length(recoiled[3] - atRest[3]), 7.5f / 16) && recoiled[0] == atRest[0],
          "first-person recoil translates the spear without changing its orientation");

    const auto spearRest = bedrock::FirstPersonSpearTransform({}, 0, false, false, 0, 0);
    const auto leftSpear = bedrock::FirstPersonSpearTransform({}, 0, true, false, 0, 0);
    const auto loweredSpear = bedrock::FirstPersonSpearTransform({}, 1, false, false, 0, 0);
    const auto contactSpear = bedrock::FirstPersonSpearTransform({}, 0, false, false, 7.5f / 16, 0);
    Check(spearRest[3].x > 0 && spearRest[3].y > 0 && spearRest[3].z < 0 &&
              Close(spearRest[3].x, -leftSpear[3].x) && Close(spearRest[3].z, leftSpear[3].z),
          "the Bedrock tip sits upright in front of the camera in either hand");
    Check(Close(spearRest[3].y - loweredSpear[3].y, kBedrockPlayerModelScale * 10.0f / 16) &&
              Close(glm::length(contactSpear[3] - spearRest[3]), kBedrockPlayerModelScale * 7.5f / 16),
          "equip lowers the whole grip and contact retracts along the shaft");

    perlin::attachable::GeometryLibrary meshLibrary;
    meshLibrary.Load(R"({"format_version":"1.16.0","minecraft:geometry":[{
        "description":{"identifier":"geometry.test_mesh","texture_width":32,"texture_height":16},
        "bones":[{"name":"test","texture_meshes":[{"texture":"test","use_pixel_depth":false}]}]
    }]})");
    const auto* meshGeometry = meshLibrary.Find("geometry.test_mesh");
    Check(meshGeometry != nullptr, "load synthetic voxel geometry");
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
    Check(!voxelMesh.extras.empty() && voxelMesh.extras.front().quads.size() >= 2,
          "the texture mesh has front and back faces");
    const auto& faces = voxelMesh.extras.front().quads;
    Check(Close(faces[0].p[2].x, 16) && Close(faces[0].p[2].z, 8) &&
              Close(faces[0].p[0].y - faces[1].p[0].y, 0.5f),
          "texture-depth mode uses cubic voxels even with a non-square texture");

    Entity player;
    player.isPlayer = true;
    QueryContext c;
    c.e = &player;
    c.bodyYaw = 175;
    c.headYaw = -175;
    c.limbAmount = 1;
    const auto pose = [&](float attack = 0, bool left = false, bool eating = false) {
        return bedrock::PlayerPose(c, attack, left, eating);
    };

    const auto walking = pose();
    Check(Close(walking.at("head").rotation.y, 10), "wrap head yaw");
    Check(Close(walking.at("rightarm").rotation.x, -57.3f), "forward arm swing");
    Check(Close(walking.at("leftleg").rotation.x, -80.22f), "opposite leg swing");
    player.molangVariables.Set("tcos0", 400);
    player.molangVariables.Set("attack_time", 1);
    Check(pose().at("rightarm").rotation == walking.at("rightarm").rotation,
          "pack variables changed native stride");
    player.mainHand = "minecraft:stick";
    Check(Close(pose().at("rightarm").rotation.x, -46.65f), "reduce stride with a held item");
    c.limbAmount = 0;
    for (const char* tool : {"minecraft:brush", "minecraft:spyglass"}) {
        player.mainHand = tool;
        player.offHand = "minecraft:stick";
        const float restingRoll = pose().at("leftarm").rotation.z;
        Check(restingRoll < 0, "holding a brush or spyglass keeps the idle sway");
        c.using_ = c.useOffhand = true;
        Check(Close(pose().at("leftarm").rotation.z, restingRoll),
              "using the other hand keeps the idle sway");
        c.useOffhand = false;
        Check(Close(pose().at("leftarm").rotation.z, 0), "using a brush or spyglass steadies the free arm");
        c.classic = true;
        Check(Close(pose().at("leftarm").rotation.z, restingRoll), "classic animations keep the idle sway");
        c.classic = false;
        std::swap(player.mainHand, player.offHand);
        c.useOffhand = true;
        Check(Close(pose().at("rightarm").rotation.z, 0), "using the tool offhand steadies the main arm");
        c.using_ = c.useOffhand = false;
    }
    player.mainHand = "minecraft:goat_horn";
    player.offHand = player.mainHand;
    player.molangVariables.Set("is_tooting_goat_horn", 1);
    Check(!pose().contains("rightitem"), "a pack variable cannot raise an idle horn");
    c.using_ = true;
    c.pitch = -50;
    const auto horn = pose();
    Check(horn.at("rightarm").rotation == glm::vec3(-136, -20, 5) &&
              horn.at("rightitem").position == glm::vec3(4, 0, 1) &&
              horn.at("rightitem").rotation == glm::vec3(15, 0, 100) && !horn.contains("leftitem") &&
              Close(horn.at("leftarm").rotation.z, 0),
          "the horn turns at the wrist while sounding and stops the idle arm sway");
    c.useOffhand = true;
    const auto leftHorn = pose();
    Check(leftHorn.at("leftitem").position == glm::vec3(-4, 0, 1) &&
              leftHorn.at("leftitem").rotation == glm::vec3(15, 0, -100) && !leftHorn.contains("rightitem"),
          "the horn pose mirrors on the hand actually in use");
    c.using_ = c.useOffhand = false;
    c.pitch = 0;
    player.offHand.clear();

    c.using_ = true;
    for (const char* tool : {"minecraft:brush", "minecraft:goat_horn", "minecraft:spyglass"}) {
        player.mainHand = tool;
        const float idlePitch = pose().at("rightarm").rotation.x;
        c.limbAmount = 1;
        Check(Close(pose().at("rightarm").rotation.x, idlePitch - 28.65f) &&
                  Close(pose(0, true).at("leftarm").rotation.x, idlePitch + 28.65f),
              "Bedrock tool use retains the held-item walk motion in either hand");
        c.limbAmount = 0;
        c.classic = true;
        Check(Close(pose().at("rightarm").rotation.x, idlePitch + 18),
              "classic tool poses retain their previous fixed aim");
        c.classic = false;
        player.flags = flag::Sneaking;
        const float expectedDrop = player.mainHand == "minecraft:spyglass" ? 20.7f : 5.7f;
        Check(Close(pose().at("rightarm").rotation.x, idlePitch - expectedDrop),
              "Bedrock tool use layers over crouching");
        player.flags = 0;
    }
    player.mainHand = "minecraft:spyglass";
    player.flags = flag::Swimming;
    c.swimAmount = 1;
    const auto aimingInWater = pose().at("rightarm").rotation;
    c.using_ = false;
    Check(aimingInWater == pose().at("rightarm").rotation,
          "the swim stroke takes precedence over spyglass aim");
    c.swimAmount = 0;
    player.flags = 0;
    player.mainHand = "minecraft:wooden_spear";
    std::array<bedrock::SpearAttachmentMotion, 2> holdGrip, jabGrip;
    const auto spearHold = bedrock::PlayerPose(c, 0, false, false, false, &holdGrip);
    const auto spearJab = bedrock::PlayerPose(c, 0.2f / 0.65f, true, false, false, &jabGrip);
    Check(Close(spearHold.at("rightarm").rotation.x, -30) &&
              Close(spearHold.at("rightitem").position.z, -1.5f),
          "third-person ready grip aims the spear with the leading arm");
    Check(spearJab.at("leftarm").rotation.x < -30 && Close(spearJab.at("leftitem").position.z, -1.5f) &&
              jabGrip[true].reach < 0 && Close(holdGrip[false].reach, 0),
          "third-person jab keeps the left-hand anchor and extends the spear from it");
    Check(!pose().contains("rightitem"), "spear pose requires Bedrock Animations");
    const auto spearPitch = [&] {
        return bedrock::PlayerPose(c, 0, false, false, false, &holdGrip).at("rightarm").rotation.x;
    };
    c.pitch = 25;
    c.swimAmount = 0.5f;
    Check(Close(spearPitch(), -5), "the spear returns to standing aim as the swim pose fades out");
    c.swimAmount = 0;
    player.flags = flag::Swimming;
    Check(Close(spearPitch(), -115), "swimming sets spear pitch as soon as the swim starts");
    player.flags = flag::Gliding;
    Check(Close(spearPitch(), -115), "gliding holds the spear at a fixed pitch");
    player.flags = 0;
    player.crawling = true;
    Check(Close(spearPitch(), -90), "crawling aims the spear with the head");
    player.crawling = false;
    c.pitch = 0;
    player.offHand = player.mainHand;
    const auto bothSpears = bedrock::PlayerPose(c, 0, false, false, false, &holdGrip);
    const auto mainJab = bedrock::PlayerPose(c, 0.2f / 0.65f, false, false, false, &jabGrip);
    Check(mainJab.at("leftarm").rotation == bothSpears.at("leftarm").rotation &&
              Close(jabGrip[true].reach, 0) && jabGrip[false].reach < 0,
          "the offhand spear keeps its resting pose through a main-hand jab");
    const auto offJab = bedrock::PlayerPose(c, 0.2f / 0.65f, false, false, true, &jabGrip);
    Check(offJab.at("rightarm").rotation == bothSpears.at("rightarm").rotation &&
              Close(jabGrip[false].reach, 0) && jabGrip[true].reach < 0,
          "the offhand jabs with its own spear");
    c.using_ = c.useOffhand = true;
    c.usedTicks = 10;
    const auto offCharge = bedrock::PlayerPose(c, 0, false, false, false, &holdGrip);
    Check(offCharge.at("leftarm").rotation != bothSpears.at("leftarm").rotation &&
              offCharge.at("rightarm").rotation == bothSpears.at("rightarm").rotation &&
              holdGrip[true].roll != 0 && Close(holdGrip[false].roll, 0),
          "the arm and item rotation charge on the active hand alone");
    c.swimAmount = 1;
    const auto swimming = bedrock::PlayerPose(c, 0, false, false, false, &holdGrip);
    const auto swimmingLeft = bedrock::PlayerPose(c, 0, true, false, false, &holdGrip);
    Check(Close(swimming.at("leftarm").rotation.x, swimmingLeft.at("rightarm").rotation.x) &&
              Close(swimming.at("leftitem").rotation.x, swimmingLeft.at("rightitem").rotation.x),
          "during swimming the offhand spear mirrors the pitch for either handedness");
    c.swimAmount = 0;
    c.using_ = c.useOffhand = false;
    c.usedTicks = 0;
    player.offHand.clear();
    player.mainHand.clear();
    const auto attack = pose(0.25f);
    const auto mirrored = pose(0.25f, true);
    const auto offhand = bedrock::PlayerPose(c, 0.25f, false, false, true);
    const auto leftHandedOffhand = bedrock::PlayerPose(c, 0.25f, true, false, true);
    Check(attack.at("rightarm").rotation.x < attack.at("leftarm").rotation.x, "main arm leads attack");
    Check(attack.at("rightarm").rotation.y == -mirrored.at("leftarm").rotation.y, "mirror swing yaw");
    Check(offhand.at("leftarm").rotation == mirrored.at("leftarm").rotation &&
              leftHandedOffhand.at("rightarm").rotation == attack.at("rightarm").rotation,
          "offhand attacks lead with the opposite arm for either handedness");
    constexpr float peakTwist = 0.0625f;
    Check(Close(pose(peakTwist).at("body").rotation.y, 10) &&
              Close(pose(peakTwist, true).at("body").rotation.y, -10) &&
              Close(bedrock::PlayerPose(c, peakTwist, false, false, true).at("body").rotation.y, -10),
          "Bedrock melee twists the torso by ten degrees toward the attacking hand");
    player.javaEdition = true;
    Check(Close(pose(peakTwist).at("body").rotation.y, 5), "the Java fallback keeps its prior twist");
    player.javaEdition = false;
    player.mainHand = "minecraft:diamond_sword";
    player.offHand = "minecraft:diamond_spear";
    const auto offhandJab = bedrock::PlayerPose(c, peakTwist, false, false, true, &jabGrip);
    Check(Close(offhandJab.at("body").rotation.y, -10) && jabGrip[true].reach < 0 &&
              offhandJab.at("rightarm").rotation == pose().at("rightarm").rotation,
          "an offhand spear jab extends its own grip without restarting the sword arm");
    std::swap(player.mainHand, player.offHand);
    const auto rightJab = bedrock::PlayerPose(c, peakTwist, false, false, false, &jabGrip);
    Check(Close(rightJab.at("body").rotation.y, 10) && jabGrip[false].reach < 0,
          "a right-hand spear jab applies the torso twist only once");
    player.mainHand.clear();
    player.offHand.clear();
    Check(pose(1).at("rightarm").rotation == pose().at("rightarm").rotation,
          "finished swing returns to idle");

    player.flags = flag::Sneaking;
    Check(Close(pose().at("root").rotation.x, 28), "crouch at the root");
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
        Check(glm::length(aimBones[2][axis] - look[axis]) < 0.0001f,
              "crouching and swinging keep the Bedrock head aligned with the look direction");
    const glm::vec4 neck(headBone.pivot, 1);
    const glm::vec4 movedNeck(headBone.pivot + crouchingAttack.at("head").position, 1);
    Check(glm::length(aimBones[2] * neck - aimBones[1] * movedNeck) < 0.0001f,
          "the aim keeps the neck attached to the crouching torso");
    perlin::attachable::BoneWorlds armorBones;
    perlin::attachable::ComputeBoneWorlds(aimRig, crouchingAttack, armorBones);
    Check(armorBones.at("head") == aimBones[2], "armor and skin use the same head orientation");
    c.classic = true;
    Check(!pose().at("head").entityRelativeRotation, "classic head poses keep parent-relative rotation");
    c.classic = false;
    c.pitch = 0;
    player.flags = flag::Riding;
    Check(Close(pose().at("leftleg").rotation.y, -18), "riding leg spread");
    for (const auto* mount :
         {"minecraft:boat", "minecraft:chest_boat", "minecraft:minecart", "minecraft:strider"}) {
        player.riderRootYOffset = bedrock::RiderRootYOffset(mount);
        const auto seated = pose();
        Check(Close(seated.at("root").position.y, -3) && Close(seated.at("rightleg").rotation.x, -81) &&
                  Close(seated.at("leftarm").rotation.x, -36),
              "Bedrock lowers the mounted pose for a boat, minecart or strider");
    }
    Check(Close(bedrock::RiderRootYOffset("minecraft:horse"), 0), "a horse uses the normal riding height");
    BedrockRiderRotation seatTurn{true, 35, -90};
    Check(Close(seatTurn.BodyYaw(100, 25), 10) && Close(seatTurn.ViewYaw(100, 100, 0), 45) &&
              Close(seatTurn.ViewYaw(100, -90, 0), -25),
          "a locked seat fixes the torso and limits the view symmetrically around its heading");
    Check(Close(seatTurn.ViewYaw(-80, -178, 15), -163),
          "a turning mount carries the rider's view across the yaw wrap");
    seatTurn.Merge({false, {}, {}});
    Check(Close(seatTurn.BodyYaw(100, 25), 25) && Close(seatTurn.ViewYaw(100, 25, 30), 25),
          "an unlocked seat follows the rider and leaves the view free");
    player.flags = 0;
    Check(!pose().contains("root"), "dismounting stops the rider's root offset");
    player.riderRootYOffset = 0;
    c.using_ = true;
    player.mainHand = "minecraft:bow";
    c.maxUseTicks = 72000;
    Check(!pose().contains("rightitem"), "bow only twists the wrist after the draw starts");
    c.usedTicks = 1;
    const auto bow = pose();
    Check(Close(bow.at("leftarm").rotation.y, 37.5f) && Close(bow.at("rightarm").rotation.x, -90),
          "draw bow with both arms");
    Check(Close(bow.at("rightitem").rotation.y, -10) && Close(pose(0, true).at("leftitem").rotation.y, 10),
          "the drawing hand twists the held bow inward");
    player.mainHand = "minecraft:crossbow";
    c.usedTicks = 25;
    Check(Close(pose().at("leftarm").rotation.y, 30), "crossbow reaches full draw");
    c.usedTicks = 10;
    const float unenchantedDraw = pose().at("leftarm").rotation.y;
    player.mainHandCrossbow.quickCharge = 3;
    Check(unenchantedDraw < 30 && Close(pose().at("leftarm").rotation.y, 30),
          "Quick Charge speeds up the third-person bow arm");
    player.mainHandCrossbow.projectile = perlin::CrossbowState::Projectile::Arrow;
    c.using_ = false;
    c.blocking = true;
    player.offHand = "minecraft:shield";
    const auto loadedShield = pose().at("leftitem");
    Check(Close(loadedShield.position.x, 2.5f) && Close(loadedShield.rotation.y, 10),
          "the offhand shield tucks away from the loaded crossbow");
    player.mainHand = "minecraft:shield";
    Check(pose().contains("leftitem") && !pose().contains("rightitem"),
          "only the offhand shield raises when both hands hold shields");
    c.offhandParity = true;
    Check(pose().contains("rightitem") && !pose().contains("leftitem"),
          "offhand parity raises the active main-hand shield");
    c.offhandParity = false;
    player.offHand.clear();
    Check(Close(pose().at("rightitem").rotation.y, -60), "the main-hand shield turns in front of the player");
    player.mainHand = "minecraft:crossbow";
    c.blocking = false;
    const auto crossbowAim = [&](bool left) {
        auto p = pose(0, left);
        bedrock::HoldCrossbow(p, c, left);
        return p;
    };
    const auto aimed = crossbowAim(false);
    const auto leftAimed = crossbowAim(true);
    Check(Close(aimed.at("rightarm").rotation.x, -93) && Close(aimed.at("leftarm").rotation.y, 47) &&
              Close(leftAimed.at("leftarm").rotation.x, -93) &&
              Close(leftAimed.at("rightarm").rotation.y, -32),
          "loaded crossbow aims with both arms and follows the player's head");
    player.flags = flag::Swimming;
    Check(crossbowAim(false).at("rightarm").rotation == pose().at("rightarm").rotation,
          "the loaded crossbow preserves swimming arm rotation");
    player.flags = 0;
    c.using_ = true;
    player.mainHand = "minecraft:trident";
    c.usedTicks = 0;
    Check(Close(pose().at("rightarm").rotation.x, -152.5f),
          "trident charge retains part of the resting arm pitch");
    c.usedTicks = 10;
    Check(Close(pose().at("rightarm").rotation.x, -175) && Close(pose(0, true).at("leftarm").rotation.z, 0),
          "trident reaches full charge and cancels the resting arm roll on either hand");
    player.mainHand = "minecraft:apple";
    c.usedTicks = 4;
    Check(Close(pose(0, false, true).at("rightarm").rotation.x, -78), "lift food");
    c.using_ = false;
    Entity swimmer;
    bedrock::SwimBlend swimBlend;
    swimmer.crawling = true;
    swimBlend.Tick(swimmer);
    Check(Close(swimBlend.Sample(0), 0) && Close(swimBlend.Sample(0.5f), 0.05f) &&
              Close(swimBlend.Sample(1), 0.1f),
          "crawl starts the ten-tick swim blend and interpolates between ticks");
    for (int tick = 0; tick < 4; ++tick)
        swimBlend.Tick(swimmer);
    Check(Close(swimBlend.Sample(1), 0.5f), "crawl reaches half tilt after five ticks");
    swimmer.crawling = false;
    swimmer.SetFlag(flag::Swimming);
    for (int tick = 0; tick < 7; ++tick)
        swimBlend.Tick(swimmer);
    Check(Close(swimBlend.Sample(0), 1) && Close(swimBlend.Sample(1), 1),
          "swimming continues the crawl blend and clamps at full tilt");
    swimmer.flags = 0;
    for (int tick = 0; tick < 5; ++tick)
        swimBlend.Tick(swimmer);
    Check(Close(swimBlend.Sample(1), 0.5f), "standing up recovers half the tilt after five ticks");
    for (int tick = 0; tick < 7; ++tick)
        swimBlend.Tick(swimmer);
    Check(Close(swimBlend.Sample(0), 0) && Close(swimBlend.Sample(1), 0), "swim blend settles at zero");

    QueryContext transition;
    transition.e = &swimmer;
    transition.pitch = 30;
    transition.limbAmount = 1;
    transition.swimAmount = 0.25f;
    transition.swimTime = 0.7f;
    swimmer.SetFlag(flag::Swimming);
    const auto enteringWater = bedrock::PlayerPose(transition, 0, false, false);
    Check(Close(enteringWater.at("root").rotation.x, 30) &&
              Close(enteringWater.at("head").rotation.x, 11.25f) &&
              Close(enteringWater.at("rightarm").rotation.z, -107.2f) &&
              Close(enteringWater.at("rightleg").rotation.x, 4.3f),
          "the stroke uses its full angle while the trunk, head, and kick ease into swimming");
    swimmer.flags = 0;
    Check(Close(bedrock::PlayerPose(transition, 0, false, false).at("head").rotation.x, 30),
          "the swimmer looks ahead again as the body returns upright");
    swimmer.crawling = true;
    transition.swimAmount = 0;
    transition.limbSwing = 10.5f;
    const auto startingCrawl = bedrock::PlayerPose(transition, 0, false, false);
    Check(Close(startingCrawl.at("root").rotation.x, 0) &&
              Close(startingCrawl.at("rightarm").rotation.z, -107.2f),
          "crawl starts the distance-driven arm stroke before the first full tick");
    c.swimAmount = 1;
    c.pitch = 30;
    Check(Close(pose().at("root").rotation.x, 120), "swim follows pitch");
    c.life = 21;
    c.swimTime = 0.7f;
    Check(Close(pose().at("rightarm").rotation.z, -107.2f), "stroke follows swim time");
    c.swimTime += 1.3f;
    Check(Close(pose().at("rightarm").rotation.z, -107.2f), "stroke repeats");
    player.crawling = true;
    const auto crawling = pose();
    c.life += 0.5f;
    c.swimTime += 0.5f;
    Check(Close(crawling.at("root").rotation.x, 90) &&
              crawling.at("leftarm").rotation == pose().at("leftarm").rotation,
          "crawl follows distance and stays level");

    for (bool slim : {false, true}) {
        for (int frame = 0; frame <= 20; ++frame) {
            const float swing = frame / 20.0f;
            const auto arm = bedrock::ArmTransform(swing, 0, false, slim);
            const auto right = arm * glm::vec4(-1, 10, 0, 1);
            const auto left = bedrock::ArmTransform(swing, 0, true, slim) * glm::vec4(1, 10, 0, 1);
            Check(Close(right.x, -left.x) && Close(right.y, left.y) && Close(right.z, left.z) && right.z < 0,
                  "first-person fists mirror in front of camera");
        }
    }
    const auto rest = bedrock::ItemTransform(0, 0, false);
    const auto strike = bedrock::ItemTransform(0.25f, 0, false);
    Check(Close(strike[3].x, 0.16f) && Close(strike[3].y, -0.52f) && Close(strike[3].z, -0.861421f),
          "held item reaches maximum inward travel a quarter into the swing");
    Check(Close(strike[1].x, -0.602609f) && Close(strike[1].y, 0.163176f) && Close(strike[1].z, -0.781176f),
          "sword sweeps diagonally in the model grip frame");
    const auto mirror = glm::scale(glm::mat4(1), glm::vec3(-1, 1, 1));
    for (int frame = 0; frame <= 100; ++frame) {
        const float swing = frame / 100.0f;
        const auto item = bedrock::ItemTransform(swing, 0, false);
        const auto left = bedrock::ItemTransform(swing, 0, true);
        Check(item[3].y >= -0.7201f && item[3].y <= -0.3199f, "item stays within the vertical swing arc");
        const auto mirrored = mirror * item * mirror;
        for (int column = 0; column < 4; ++column)
            Check(glm::length(mirrored[column] - left[column]) < 0.0001f, "mirror item travel and rotation");
    }
    Check(bedrock::ItemTransform(1, 0, false) == rest, "item swing returns to rest");
    Check(Close(bedrock::ItemTransform(0, 1, false)[3].y, -1.12f), "equip lowers the item by 0.6");
    Check(bedrock::HandBob(1.0f, 0) == glm::vec3(0), "idle hand has no step displacement");
    std::puts("bedrock_animation_selftest passed");
}
