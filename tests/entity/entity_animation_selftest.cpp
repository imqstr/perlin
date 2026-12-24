#include "client/systems/entity/JavaAnimation.hpp"
#include "client/systems/actor/Emote.hpp"
#include "util/Angles.hpp"
#include "../support/TestData.hpp"
#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <array>
#include <fstream>
#include <sstream>
using namespace perlin;
using namespace perlin::entity::java;

namespace {
    struct Trace {
        float body;
        int ticks;
    };
    Trace TraceBody(int fps) {
        BodyRotation body;
        body.Reset(0);
        double remainder = 0, previousTick = 0;
        int ticks = 0;
        for (int frame = 1; frame <= fps * 6; ++frame) {
            const double dt = 1.0 / fps, end = double(frame) / fps;
            remainder += dt;
            while (remainder + 1e-10 >= 0.05) {
                remainder = std::max(0.0, remainder - 0.05);
                const double t = end - remainder;
                const auto position = [](double time) {
                    return std::min(time, 2.0) * 2.0 - std::max(time - 4.0, 0.0) * 2.0;
                };
                const double dx = position(t) - position(previousTick);
                body.PlayerTick(dx, 0, 179.0f + float(t) * 2, t > 3 && t < 3.5);
                previousTick = t;
                ++ticks;
            }
        }
        const float p = float(remainder / 0.05);
        return {body.Sample(p), ticks};
    }
    void CheckJavaReference(const std::string& file) {
        std::ifstream input(file);
        ASSERT_TRUE(input.good()) << file;
        std::string line;
        int cases = 0;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream row(line);
            PlayerState s;
            int id, right, left;
            row >> id >> s.headYaw >> s.pitch >> s.walk >> s.speed >> s.age >> s.attack >> s.swim >>
                s.speedScale >> s.useTicks >> s.chargeTicks >> s.crouching >> s.riding >> s.gliding >>
                s.usingItem >> s.useLeft >> s.mainLeft >> s.attackLeft >> right >> left;
            s.swinging = true;
            s.right = static_cast<ArmPose>(right);
            s.left = static_cast<ArmPose>(left);
            // The reference is newer than 1.20.1, which poses the hand in use and a raised shield differently.
            if (s.usingItem || s.right == ArmPose::Block || s.left == ArmPose::Block)
                continue;
            const auto p = AnimatePlayer(s);
            const std::array<const Part*, 6> parts = {&p.head,    &p.body,     &p.rightArm,
                                                      &p.leftArm, &p.rightLeg, &p.leftLeg};
            for (int bone = 0; bone < 6; ++bone)
                for (int axis = 0; axis < 6; ++axis) {
                    float expected = 0;
                    row >> expected;
                    ASSERT_FALSE(row.fail()) << line;
                    if (s.crouching && bone >= 4 && axis == 4)
                        expected = -0.2f;
                    const float actual =
                        axis < 3 ? parts[bone]->rotation[axis] : parts[bone]->offset[axis - 3];
                    EXPECT_NEAR(actual, expected, .00003f)
                        << "pose " << id << " bone " << bone << " axis " << axis;
                }
            ++cases;
        }
        EXPECT_EQ(cases, 109);
    }
    void CheckJava17Reference(const std::string& file) {
        std::ifstream input(file);
        ASSERT_TRUE(input.good()) << file;
        std::string line;
        int cases = 0;
        while (std::getline(input, line)) {
            if (line.empty() || line[0] == '#')
                continue;
            std::istringstream row(line);
            PlayerState s;
            int id, crouch, riding, held;
            row >> id >> s.headYaw >> s.pitch >> s.walk >> s.speed >> s.age >> s.attack >> crouch >> riding >>
                held;
            s.crouching = crouch != 0;
            s.riding = riding != 0;
            s.right = held == 0 ? ArmPose::Empty : held == 1 ? ArmPose::Item : ArmPose::Bow;
            s.usingItem = held == 2;
            const auto p = AnimatePlayerClassic(s);
            const std::array<const Part*, 6> parts = {&p.head,    &p.body,     &p.rightArm,
                                                      &p.leftArm, &p.rightLeg, &p.leftLeg};
            for (int bone = 0; bone < 6; ++bone)
                for (int axis = 0; axis < 6; ++axis) {
                    float expected = 0;
                    row >> expected;
                    ASSERT_FALSE(row.fail()) << line;
                    const float actual =
                        axis < 3 ? parts[bone]->rotation[axis] : parts[bone]->offset[axis - 3];
                    EXPECT_NEAR(actual, expected, .0001f)
                        << "pose " << id << " bone " << bone << " axis " << axis;
                }
            ++cases;
        }
        EXPECT_EQ(cases, 400);
    }
    glm::mat4 JavaRotation(glm::vec3 r) {
        return glm::rotate(glm::mat4(1), -r.z, glm::vec3(0, 0, 1)) *
               glm::rotate(glm::mat4(1), r.y, glm::vec3(0, 1, 0)) *
               glm::rotate(glm::mat4(1), -r.x, glm::vec3(1, 0, 0));
    }

    template <class Pos, class Head>
    float RunClock(int fps, double seconds, Pos pos, Head head, float& maxOffset, bool swinging = false) {
        PlayerBodyClock clock;
        float body = 0;
        maxOffset = 0;
        for (int frame = 0; frame <= int(seconds * fps); ++frame) {
            const double t = double(frame) / fps;
            const auto [x, z] = pos(t);
            body = clock.Frame(kPlayerBody, x, z, head(t), frame == 0 ? 0.0 : 1.0 / fps, swinging, false, 0);
            if (frame > 0)
                maxOffset = std::max(maxOffset, std::abs(perlin::math::WrapDegrees(head(t) - body)));
        }
        return body;
    }
}
class EntityAnimationTest : public testing::Test {
protected:
    void SetUp() override {
        lib.Load(R"({"minecraft:geometry":[{"description":{"identifier":"geometry.test"},"bones":[
      {"name":"root"},{"name":"waist","parent":"root"},
      {"name":"body","parent":"waist","pivot":[0,24,0]},
      {"name":"head","parent":"body","pivot":[0,24,0]},
      {"name":"rightarm","parent":"body","pivot":[-5,22,0]},
      {"name":"rightsleeve","parent":"rightarm","pivot":[-5,22,0]},
      {"name":"leftarm","parent":"body","pivot":[5,22,0]},
      {"name":"rightleg","parent":"root","pivot":[-1.9,12,0]},
      {"name":"leftleg","parent":"root","pivot":[1.9,12,0]}]}]})");
        baseGeometry = lib.Find("geometry.test");
        ASSERT_TRUE(baseGeometry);
    }
    attachable::GeometryLibrary lib;
    const attachable::Geometry* baseGeometry = nullptr;
};

TEST_F(EntityAnimationTest, PosesMatchTheReference) {
    CheckJavaReference(perlin::test::testData("entity/data/java_animation_reference.txt"));
}

TEST_F(EntityAnimationTest, OldPosesMatchTheReference) {
    CheckJava17Reference(perlin::test::testData("entity/data/java17_animation_reference.txt"));
}

TEST_F(EntityAnimationTest, BodyFollowsTheHeadAndTheMovement) {
    EXPECT_NEAR(Turn(179, -179, 0.5f), 180, 0.0001f);
    BodyRotation b;
    b.Reset(0);
    b.PlayerTick(0, 0, 40, false);
    EXPECT_NEAR(b.current, 0, 0.0001f);
    b.PlayerTick(0, 0, 100, false);
    EXPECT_NEAR(b.current, 50, 0.0001f);
    b.Reset(0);
    b.PlayerTick(0.1, 0, 0, false);
    EXPECT_NEAR(b.current, -27, 0.0001f);
    b.Reset(0);
    b.PlayerTick(0, -0.1, 0, false);
    EXPECT_NEAR(b.current, 0, 0.0001f);
    b.Reset(179);
    b.PlayerTick(0, 0, -179, true);
    EXPECT_NEAR(b.current, 179.6f, 0.0001f);
}

TEST_F(EntityAnimationTest, ClassicBodyTurns) {
    BodyRotation classic;
    classic.Reset(0);
    for (int i = 0; i < 60; ++i)
        classic.ClassicPlayerTick(0, -0.2, 0, false);
    EXPECT_NEAR(perlin::math::WrapDegrees(classic.current), 0.0f, .01f);
    // Moving backward does not turn the torso around. A large head turn
    // is still limited to the classic 75 degree separation.
    classic.Reset(0);
    classic.ClassicPlayerTick(0.2, 0, 0, false);
    EXPECT_NEAR(classic.current, -27.0f, 0.0001f);
    classic.Reset(0);
    classic.ClassicPlayerTick(0, 0, 100, false);
    EXPECT_NEAR(classic.current, 25 + 75 * 0.2f, 0.0001f);
}

TEST_F(EntityAnimationTest, BodyDoesNotDependOnTheFrameRate) {
    const auto reference = TraceBody(20);
    for (int fps : {10, 15, 30, 60, 144, 240}) {
        auto t = TraceBody(fps);
        EXPECT_EQ(t.ticks, 120);
        EXPECT_NEAR(t.body, reference.body, .001f);
    }
}

TEST_F(EntityAnimationTest, BodyStaysCloseToTheHead) {
    float off;
    const auto still = [](double) {
        return std::pair{0.0, 0.0};
    };
    const float body = RunClock(
        60, 2, still,
        [](double t) {
            return float(std::min(t, 1.0) * 90);
        },
        off);
    EXPECT_NEAR(body, 40, .01f);
    EXPECT_LE(off, 54.51f);
    EXPECT_GT(off, 50.0f);
    RunClock(
        60, 2, still,
        [](double t) {
            return float(std::min(t, 1.0) * 40);
        },
        off);
    EXPECT_NEAR(off, 40, .01f);

    const float back = RunClock(
        60, 3,
        [](double t) {
            return std::pair{0.0, -t * 4.3};
        },
        [](double) {
            return 0.0f;
        },
        off);
    EXPECT_LT(std::abs(perlin::math::WrapDegrees(back)), .01f);
}

TEST_F(EntityAnimationTest, SidewaysMovementTurnsTheBody) {
    float off;

    const float strafe = RunClock(
        60, 3,
        [](double t) {
            return std::pair{t * 4.3, 0.0};
        },
        [](double) {
            return 0.0f;
        },
        off);
    EXPECT_NEAR(strafe, -50, .01f);
    EXPECT_LE(off, 50.01f);

    const float diag = RunClock(
        60, 3,
        [](double t) {
            return std::pair{t * 3.0, t * 3.0};
        },
        [](double) {
            return 0.0f;
        },
        off);
    EXPECT_NEAR(diag, -45, .05f);

    const float swing = RunClock(
        60, 3,
        [](double t) {
            return std::pair{t * 4.3, 0.0};
        },
        [](double) {
            return 0.0f;
        },
        off, true);
    EXPECT_LT(std::abs(perlin::math::WrapDegrees(swing)), .01f);
}

TEST_F(EntityAnimationTest, BodyClockDoesNotDependOnTheFrameRate) {
    float off;
    const auto still = [](double) {
        return std::pair{0.0, 0.0};
    };

    RunClock(
        144, 3, still,
        [](double t) {
            return float(170 + t * 20);
        },
        off);
    EXPECT_LE(off, 51.01f);

    const auto walk = [](double t) {
        return std::pair{std::sin(t) * 3.0, std::min(t, 2.0) * 2.0 - std::max(t - 3.0, 0.0) * 3.0};
    };
    const auto look = [](double t) {
        return float(t * 37.0);
    };
    const float ref = RunClock(20, 6, walk, look, off);
    for (int fps : {10, 15, 30, 60, 144, 240})
        EXPECT_NEAR(perlin::math::WrapDegrees(RunClock(fps, 6, walk, look, off) - ref), 0, 1.0f);
}

TEST_F(EntityAnimationTest, BodyClockHandlesTeleportsAndRides) {
    PlayerBodyClock c;
    c.Frame(kPlayerBody, 0, 0, 0, 0, false, false, 0);
    for (int i = 0; i < 10; ++i)
        c.Frame(kPlayerBody, 0, 0, 0, 0.05, false, false, 0);
    EXPECT_NEAR(c.Frame(kPlayerBody, 100, 0, 30, 0.05, false, false, 0), 30, 0.0001f);

    c.Reset(0, 0, 0);
    float ride = 0;
    for (int i = 0; i < 40; ++i)
        ride = c.Frame(kPlayerBody, 0, 0, 0, 0.05, false, true, 90);
    EXPECT_NEAR(ride, 68, .1f);

    for (int i = 0; i < 40; ++i)
        ride = c.Frame(kPlayerBody, 0, 0, 60, 0.05, false, true, 90);
    EXPECT_NEAR(ride, 90, .1f);
}

TEST_F(EntityAnimationTest, WalksRidesAndCrouches) {
    PlayerState state;
    state.age = 0;
    auto p = AnimatePlayer(state);
    EXPECT_NEAR(p.rightArm.rotation.z, .1f, 0.0001f);
    EXPECT_NEAR(p.leftArm.rotation.z, -.1f, 0.0001f);
    state.speed = 1;
    p = AnimatePlayer(state);
    EXPECT_NEAR(p.rightLeg.rotation.x, 1.4f, 0.0001f);
    EXPECT_NEAR(p.leftLeg.rotation.x, -1.4f, 0.0001f);
    state.riding = true;
    p = AnimatePlayer(state);
    EXPECT_NEAR(p.rightLeg.rotation.x, -1.4137167f, 0.0001f);
    state.riding = false;
    state.crouching = true;
    state.attack = .3f;
    p = AnimatePlayer(state);
    EXPECT_NEAR(p.head.offset.y, -4.2f, 0.0001f);
    EXPECT_NEAR(p.rightLeg.offset.y, -0.2f, 0.0001f);
    EXPECT_NEAR(p.leftLeg.offset.y, -0.2f, 0.0001f);
    EXPECT_NEAR(p.body.rotation.x, .5f, 0.0001f);
    EXPECT_GT(std::abs(p.body.rotation.y), .01f);
}

TEST_F(EntityAnimationTest, EmotesRaiseTheRightArm) {
    const emotes::Playback wave{emotes::Id::Wave, {}};
    const auto sample = emotes::Sample(wave, wave.started + std::chrono::milliseconds(610));
    PlayerPose waving{};
    sample.Blend(waving.rightArm.rotation, waving.leftArm.rotation, waving.head.rotation,
                 waving.body.rotation, waving.rightLeg.rotation, waving.leftLeg.rotation, glm::radians(1.f));
    attachable::Pose classic, native;
    EXPECT_TRUE(ApplyPlayerPose(waving, baseGeometry, classic));
    sample.Blend(native["rightarm"].rotation, native["leftarm"].rotation, native["head"].rotation,
                 native["body"].rotation, native["rightleg"].rotation, native["leftleg"].rotation);
    for (const auto* pose : {&classic, &native}) {
        glm::mat4 arm, sleeve;
        glm::vec3 shoulder, unused;
        EXPECT_TRUE(attachable::BoneWorld(*baseGeometry, *pose, "rightarm", arm, shoulder));
        EXPECT_TRUE(attachable::BoneWorld(*baseGeometry, *pose, "rightsleeve", sleeve, unused));
        const glm::vec4 restHand(-6, 12, 0, 1);
        const auto hand = arm * restHand;
        EXPECT_GT(hand.y, shoulder.y);
        EXPECT_LT(hand.x, shoulder.x);
        EXPECT_LT(glm::length(hand - sleeve * restHand), .001f);
    }
}

TEST_F(EntityAnimationTest, HeadAimIgnoresTheTorso) {
    attachable::AnimationLibrary clips;
    clips.LoadAnimations(R"({"animations":{
          "look":{"bones":{"head":{"relative_to":{"rotation":"entity"},"rotation":[20,10,0]}}},
          "nod":{"bones":{"head":{"rotation":[20,10,0]}}},
          "swing":{"bones":{"body":{"rotation":[0,30,0]}}}}})");
    const auto headAim = [&](const char* head, float weight, attachable::Pose& pose) {
        molang::Scope scope;
        attachable::Apply(*clips.Find(head), scope, 0, weight, pose);
        attachable::Apply(*clips.Find("swing"), scope, 0, 1, pose);
        glm::mat4 world;
        glm::vec3 pivot;
        EXPECT_TRUE(attachable::BoneWorld(*baseGeometry, pose, "head", world, pivot));
        return glm::mat3(world);
    };
    const auto same = [](const glm::mat3& a, const glm::mat3& b) {
        return glm::length(a[0] - b[0]) + glm::length(a[1] - b[1]) + glm::length(a[2] - b[2]) < .001f;
    };
    const glm::mat3 aim(attachable::EulerZYX({20, 10, 0})), torso(attachable::EulerZYX({0, 30, 0}));
    attachable::Pose swinging, nodding, unlooked;
    EXPECT_TRUE(same(headAim("look", 1, swinging), aim)); // a swing turns the torso under the head
    EXPECT_TRUE(same(headAim("nod", 1, nodding), torso * aim));
    EXPECT_TRUE(same(headAim("look", 0, unlooked), torso));
    PlayerPose java{};
    java.head.rotation.x = .3f;
    java.body.rotation.y = .2f;
    EXPECT_TRUE(ApplyPlayerPose(java, baseGeometry, swinging));
    glm::mat4 world;
    glm::vec3 pivot;
    EXPECT_TRUE(attachable::BoneWorld(*baseGeometry, swinging, "head", world, pivot));
    EXPECT_TRUE(same(glm::mat3(world), glm::mat3(JavaRotation(java.head.rotation))));
}

TEST_F(EntityAnimationTest, PosesFitEveryRig) {
    PlayerState state;
    auto p = AnimatePlayer(state);
    state.speed = 1;
    state.crouching = true;
    state.attack = .3f;
    for (bool armor : {false, true}) {
        attachable::Geometry geometry = *baseGeometry;
        if (armor) {
            int torso = 0;
            for (size_t i = 0; i < geometry.bones.size(); ++i)
                if (geometry.bones[i].name == "body")
                    torso = int(i);
            for (auto& bone : geometry.bones)
                if (bone.name == "rightleg" || bone.name == "leftleg")
                    bone.parent = torso;
        } else {
            for (auto& bone : geometry.bones)
                if (bone.name == "rightarm" || bone.name == "leftarm")
                    bone.pivot.y -= .5f;
        }
        const auto* g = &geometry;
        for (float swim : {0.0f, .3f, 1.0f})
            for (float phase : {0.0f, 13.999f, 14.001f, 21.999f, 22.001f, 25.999f}) {
                state.swim = swim;
                state.walk = phase;
                state.headYaw = 50;
                state.pitch = 35;
                p = AnimatePlayer(state);
                attachable::Pose pose;
                pose["root"].rotation = {20, 30, 40};
                pose["rightsleeve"].rotation = {60, 0, 0};
                EXPECT_TRUE(ApplyPlayerPose(p, g, pose));
                std::array<std::pair<const char*, const Part*>, 6> parts = {{{"head", &p.head},
                                                                             {"body", &p.body},
                                                                             {"rightarm", &p.rightArm},
                                                                             {"leftarm", &p.leftArm},
                                                                             {"rightleg", &p.rightLeg},
                                                                             {"leftleg", &p.leftLeg}}};
                for (auto [name, part] : parts) {
                    glm::mat4 actual;
                    glm::vec3 pivot;
                    EXPECT_TRUE(attachable::BoneWorld(*g, pose, name, actual, pivot));
                    const glm::mat4 expected = glm::translate(glm::mat4(1), part->offset + pivot) *
                                               JavaRotation(part->rotation) *
                                               glm::translate(glm::mat4(1), -pivot);
                    for (int i = 0; i < 4; ++i)
                        for (int j = 0; j < 4; ++j)
                            EXPECT_NEAR(actual[i][j], expected[i][j], .003f);
                }
                glm::mat4 arm, sleeve;
                glm::vec3 pivot;
                attachable::BoneWorld(*g, pose, "rightarm", arm, pivot);
                attachable::BoneWorld(*g, pose, "rightsleeve", sleeve, pivot);
                for (int i = 0; i < 4; ++i)
                    for (int j = 0; j < 4; ++j)
                        EXPECT_NEAR(arm[i][j], sleeve[i][j], 0.0001f);
            }
    }
}

TEST_F(EntityAnimationTest, HandlesALockedHeadRotation) {
    PlayerPose p{};
    p.head.rotation = {0.3f, 1.5707963268f, -0.2f};
    attachable::Pose singularPose;
    EXPECT_TRUE(ApplyPlayerPose(p, baseGeometry, singularPose));
    glm::mat4 actual;
    glm::vec3 pivot;
    attachable::BoneWorld(*baseGeometry, singularPose, "head", actual, pivot);
    auto expected = glm::translate(glm::mat4(1), pivot) * JavaRotation(p.head.rotation) *
                    glm::translate(glm::mat4(1), -pivot);
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            EXPECT_NEAR(actual[i][j], expected[i][j], .003f);
}

TEST_F(EntityAnimationTest, ArmPoses) {
    PlayerState state;
    state.usingItem = true;
    state.right = ArmPose::Bow;
    auto p = AnimatePlayer(state);
    EXPECT_NEAR(p.rightArm.rotation.x, -1.5707964f, 0.0001f);
    EXPECT_NEAR(p.leftArm.rotation.x, -1.5707964f, 0.0001f);
    state.right = ArmPose::Block;
    state.left = ArmPose::Item;
    state.pitch = 30;
    state.headYaw = 20;
    p = AnimatePlayer(state);
    EXPECT_NEAR(p.rightArm.rotation.x, -0.9424779f, 0.0001f);
    EXPECT_NEAR(p.rightArm.rotation.y, -0.5235988f, 0.0001f);
    EXPECT_NEAR(p.leftArm.rotation.x, 0, 0.0001f);
    state.right = ArmPose::Spyglass;
    state.pitch = 90;
    p = AnimatePlayer(state);
    EXPECT_NEAR(p.rightArm.rotation.z, 0, 0.0001f);
    attachable::Pose empty;
    EXPECT_FALSE(ApplyPlayerPose(p, nullptr, empty));
}
