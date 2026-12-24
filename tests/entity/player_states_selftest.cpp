#include "client/systems/attachable/Animation.hpp"
#include "client/systems/attachable/Geometry.hpp"
#include "client/systems/entity/BedrockAnimation.hpp"
#include "../support/TestData.hpp"
#include "../support/VanillaPlayer.hpp"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <array>
#include <cmath>
#include <optional>
#include <random>
#include <sstream>

using namespace perlin;
using namespace perlin::entity;
namespace looks = perlin::entity::bedrock;

namespace {
    glm::mat4 local(const attachable::Pose& pose, const char* bone) {
        const auto found = pose.find(bone);
        const auto transform = found == pose.end() ? attachable::BoneXform{} : found->second;
        return glm::translate(glm::mat4(1), transform.position) * attachable::EulerZYX(transform.rotation);
    }

    // Advances one player at 20 Hz and samples it at any time, as the renderer does.
    class Player {
    public:
        Entity e;
        QueryContext view;
        glm::vec2 speed{0};

        Player() {
            e.isPlayer = true;
            e.onGround = true;
            view.e = &e;
            view.pitch = 20;
            view.bodyYaw = 30;
            view.headYaw = 55;
        }

        void advance(double dt) {
            view.now += dt;
            accumulator += dt;
            while (accumulator >= 0.05) {
                accumulator -= 0.05;
                swim.Tick(e);
                walk.Tick(e, glm::length(speed), 0, false);
            }
            view.glidingSpeed = e.Has(flag::Gliding) ? looks::GlidingSpeed(e.vel) : 1.0f;
            const float partial = static_cast<float>(accumulator / 0.05);
            const auto step = walk.Sample(partial);
            view.life = static_cast<float>(view.now);
            view.limbSwing = step.distance;
            view.limbAmount = step.speed;
            view.swimAmount = swim.Sample(partial);
            if (view.swimAmount > 0) {
                view.swimTime = swimming ? view.swimTime + static_cast<float>(dt) : 0;
            }
            swimming = view.swimAmount > 0;
        }

    private:
        looks::SwimBlend swim;
        looks::WalkCycle walk;
        double accumulator = 0;
        bool swimming = false;
    };

    constexpr std::array bones = {"root", "body", "head", "leftarm", "rightarm", "leftleg", "rightleg"};

    class PlayerStates : public testing::Test {
    protected:
        std::optional<test::VanillaPlayer> vanilla;
        test::VanillaPlayer::History history;
        Player player;
        float attack = 0;

        void SetUp() override {
            const std::string pack = test::vanillaPack();
            if (pack.empty()) {
                GTEST_SKIP() << "set PERLIN_VANILLA_PACK to the extracted vanilla resource pack";
            }
            vanilla.emplace(pack);
        }

        void compare(const std::string& what) {
            const auto& e = player.e;
            const double energy = glm::dot(e.vel, e.vel) / 0.2;
            const bool gliding = e.Has(flag::Gliding);
            const auto expected = vanilla->pose(
                player.view,
                {{"attack_time", attack},
                 {"gliding_speed_value", gliding ? std::max(1.0, energy * energy * energy) : 1.0},
                 {"damage_nearby_mobs", e.Has(flag::SpinAttack) && !gliding && player.view.swimAmount == 0}},
                &history);
            const auto actual = looks::PlayerPose(player.view, attack, false);
            for (const char* bone : bones) {
                const auto a = local(actual, bone), b = local(expected, bone);
                float difference = 0;
                for (int column = 0; column < 4; ++column) {
                    difference = std::max(difference, glm::length(a[column] - b[column]));
                }
                const auto show = [&](const attachable::Pose& pose) {
                    const auto found = pose.find(bone);
                    const auto x = found == pose.end() ? attachable::BoneXform{} : found->second;
                    std::ostringstream text;
                    for (const auto& v : {x.position, x.rotation}) {
                        text << v.x << ' ' << v.y << ' ' << v.z << " / ";
                    }
                    return text.str();
                };
                ASSERT_LT(difference, 0.004f)
                    << what << " at " << player.view.now << ", " << bone << "\nPerlin " << show(actual)
                    << "\nvanilla " << show(expected);
            }
            const auto head = actual.find("head");
            const auto vanillaHead = expected.find("head");
            ASSERT_EQ(head != actual.end() && head->second.entityRelativeRotation,
                      vanillaHead != expected.end() && vanillaHead->second.entityRelativeRotation)
                << what << " at " << player.view.now;
        }

        void run(const std::string& what, double seconds) {
            for (const double end = player.view.now + seconds; player.view.now < end;) {
                player.advance(1.0 / 240);
                compare(what);
                if (HasFatalFailure()) {
                    return;
                }
            }
        }
    };
}

TEST_F(PlayerStates, SwimmingStartsAndEnds) {
    player.speed = {0, 0.2f};
    run("walking", 0.53);
    player.e.SetFlag(flag::Swimming);
    run("starting to swim", 0.22);
    player.e.flags &= ~flag::Swimming;
    run("changing one's mind", 0.17);
    player.e.SetFlag(flag::Swimming);
    run("swimming", 3);
    player.e.flags &= ~flag::Swimming;
    run("standing up", 1);
}

TEST_F(PlayerStates, CrawlingStartsMovesAndEnds) {
    player.speed = {0.05f, 0};
    run("walking", 0.31);
    player.e.crawling = true;
    run("crawling", 2.5);
    player.speed = {};
    run("lying still", 0.5);
    player.e.SetFlag(flag::Sneaking);
    run("crawling while sneaking", 0.5);
    player.e.crawling = false;
    run("sneaking out of a crawl", 0.6);
    player.e.flags = 0;
    run("standing up", 0.6);
}

TEST_F(PlayerStates, GlidingKeepsTheLegsCloseToStill) {
    player.speed = {0, 0.3f};
    run("sprinting", 0.72);
    player.e.onGround = false;
    player.e.SetFlag(flag::Gliding);
    for (const double speed : {0.3, 0.6, 1.2, 1.7}) {
        player.e.vel = {0, -0.1, speed};
        player.speed = {0, static_cast<float>(speed)};
        run("gliding", 0.4);
    }
    player.e.SetFlag(flag::SpinAttack);
    run("spinning while gliding", 0.3);
    player.e.flags = flag::Swimming;
    player.e.vel = {0, 0, 0.3};
    run("gliding into water", 0.8);
    player.e.flags = flag::Gliding;
    run("gliding out of water", 0.8);
    player.e.flags = 0;
    run("landing", 0.5);
}

TEST_F(PlayerStates, SpinningWithARiptideTrident) {
    player.speed = {0, 0.25f};
    player.e.mainHand = "minecraft:stick";
    run("running", 0.4);
    player.e.SetFlag(flag::SpinAttack);
    run("spinning", 1);
    player.e.SetFlag(flag::Swimming);
    run("spinning under water", 0.6);
    player.e.flags = 0;
    run("after the spin", 1);
}

TEST_F(PlayerStates, RidingEveryKindOfMount) {
    player.speed = {0, 0.2f};
    player.e.mainHand = "minecraft:stick";
    run("walking", 0.4);
    for (const char* mount : {"minecraft:boat", "minecraft:minecart", "minecraft:horse", "minecraft:pig",
                              "minecraft:strider", "minecraft:camel", "minecraft:chest_boat"}) {
        player.e.SetFlag(flag::Riding);
        player.e.vehicleUid = 5;
        player.e.riderRootYOffset = looks::RiderRootYOffset(mount);
        run(mount, 0.4);
        player.e.SetFlag(flag::Sneaking);
        run("sneaking to get off", 0.1);
        player.e.flags &= ~flag::Sneaking;
        player.e.flags &= ~flag::Riding;
        player.e.vehicleUid = 0;
        run("dismounting", 0.2);
    }
    player.e.SetFlag(flag::Swimming);
    run("swimming to a boat", 0.6);
    player.e.flags = flag::Riding;
    player.e.riderRootYOffset = looks::RiderRootYOffset("minecraft:boat");
    run("climbing into the boat", 0.8);
}

TEST_F(PlayerStates, SleepingAndWakingUp) {
    player.speed = {0, 0.2f};
    run("walking to bed", 0.4);
    player.speed = {};
    player.e.sleeping = true;
    for (int direction = 0; direction < 4; ++direction) {
        player.e.bedDirection = direction;
        run("sleeping", 0.3);
        player.view.bodyYaw += 73;
    }
    player.e.sleeping = false;
    run("waking up", 0.5);
}

TEST_F(PlayerStates, AttackingInEveryState) {
    player.speed = {0, 0.2f};
    for (const uint64_t state : {uint64_t{0}, uint64_t{flag::Sneaking}, uint64_t{flag::Swimming},
                                 uint64_t{flag::Gliding}, uint64_t{flag::Riding}}) {
        player.e.flags = state;
        for (int frame = 0; frame < 144; ++frame) {
            player.advance(1.0 / 240);
            attack = frame >= 72 ? (frame - 72) / 72.0f : 0;
            compare("attacking in state " + std::to_string(state));
            if (HasFatalFailure()) {
                return;
            }
        }
    }
}

TEST_F(PlayerStates, AnyOrderOfStatesAtAnyFrameRate) {
    std::mt19937 random(7);
    const auto pick = [&](int count) {
        return static_cast<int>(random() % count);
    };
    for (int change = 0; change < 600; ++change) {
        constexpr std::array<uint64_t, 8> states = {0,
                                                    flag::Swimming,
                                                    flag::Gliding,
                                                    flag::Sneaking,
                                                    flag::Sneaking | flag::Swimming,
                                                    flag::SpinAttack,
                                                    flag::Riding,
                                                    flag::Riding | flag::Sneaking};
        player.e.flags = states[pick(states.size())];
        player.e.crawling = !player.e.Has(flag::Gliding) && pick(5) == 0;
        player.e.sleeping = pick(8) == 0;
        player.e.bedDirection = pick(4);
        player.e.mainHand = pick(2) ? "minecraft:stick" : "";
        player.e.riderRootYOffset = pick(2) ? -3.0f : 0.0f;
        player.e.vel = {0, 0, pick(20) * 0.1};
        player.speed = {0, pick(20) * 0.03f};
        player.view.pitch = pick(180) - 90.0f;
        player.view.headYaw = pick(3600) * 0.1f;
        for (int frame = pick(40); frame >= 0; --frame) {
            player.advance(pick(10) == 0 ? 0.13 : 0.001 + pick(100) * 0.0004);
            compare("change " + std::to_string(change));
            if (HasFatalFailure()) {
                return;
            }
        }
    }
}

TEST_F(PlayerStates, WingsFollowTheirController) {
    std::mt19937 random(11);
    looks::ElytraAnimation wings;
    vanilla->wings(player.view, history);
    wings.Sample(player.view, {});
    for (int change = 0; change < 400; ++change) {
        constexpr std::array<uint64_t, 5> states = {0, flag::Gliding, flag::Sneaking, flag::Swimming,
                                                    flag::Sneaking | flag::Gliding};
        player.e.flags = states[random() % states.size()];
        player.e.sleeping = random() % 9 == 0;
        player.e.crawling = player.e.flags != flag::Gliding && random() % 5 == 0;
        player.e.vel = {0, static_cast<int>(random() % 30) * 0.05 - 1, 0.5};
        for (int frame = random() % 50; frame >= 0; --frame) {
            player.advance(1.0 / 240);
            const auto expected = vanilla->wings(player.view, history).at("left_wing");
            const auto actual = wings.Sample(player.view, {player.e.vel.z, player.e.vel.y});
            ASSERT_LT(glm::length(actual.position - expected.position), 0.001f) << player.view.now;
            ASSERT_LT(glm::length(actual.rotation - expected.rotation), 0.01f) << player.view.now;
        }
    }
}

namespace {
    glm::mat3 headInWorld(const attachable::Pose& pose) {
        const glm::mat3 own(attachable::EulerZYX(pose.at("head").rotation));
        if (pose.at("head").entityRelativeRotation) {
            return own;
        }
        return glm::mat3(local(pose, "root")) * glm::mat3(local(pose, "body")) * own;
    }

    float turn(const glm::mat3& a, const glm::mat3& b) {
        float largest = 0;
        for (int axis = 0; axis < 3; ++axis) {
            largest = std::max(largest, glm::distance(a[axis], b[axis]));
        }
        return glm::degrees(2 * std::asin(std::min(largest / 2, 1.0f)));
    }
}

TEST(PlayerEmotes, StartEndAndInterruptionAreSmooth) {
    using namespace std::chrono;
    // The largest turn of a bone between two samples, for a player who walks away at `walks` or never.
    const auto fastest = [](const emotes::Clip& clip, uint64_t state, std::optional<int> walks) {
        Player player;
        player.e.flags = state;
        player.advance(0.6);
        emotes::Playback emote;
        const emotes::Playback::Time start{seconds(100)};
        EXPECT_TRUE(emote.Start(clip.id, start));
        std::optional<attachable::Pose> before;
        float largest = 0;
        for (int frame = 0; frame < clip.ticks * 12 + 24; ++frame) {
            player.advance(1.0 / 240);
            const auto now = start + microseconds(frame * 1000000ll / 240);
            if (frame == walks) {
                emote.Move({0, 0, 0.1}, now);
            }
            auto pose = looks::PlayerPose(player.view, 0, false);
            const auto gesture = emotes::Sample(emote, now);
            if (gesture.weight > 0) {
                looks::BlendEmote(pose, gesture);
            }
            if (before) {
                largest = std::max(largest, turn(headInWorld(*before), headInWorld(pose)));
                for (const char* bone : {"body", "leftarm", "rightarm", "leftleg", "rightleg"}) {
                    largest = std::max(largest,
                                       turn(glm::mat3(local(*before, bone)), glm::mat3(local(pose, bone))));
                }
            }
            before = std::move(pose);
        }
        return largest;
    };
    for (const uint64_t state : {uint64_t{0}, uint64_t{flag::Sneaking}}) {
        for (const auto& clip : emotes::kCatalog) {
            const float own = fastest(clip, state, std::nullopt);
            EXPECT_LT(own, 7) << clip.name;
            // The fade crosses at most half a turn in a tenth of a second.
            for (const int walks : {20, int(clip.ticks) * 5, int(clip.ticks) * 12 - 20}) {
                EXPECT_LT(fastest(clip, state, walks), own + 7.5f) << clip.name << " left at " << walks;
            }
        }
    }
}

TEST(PlayerEmotes, TheHeadFollowsTheTorso) {
    Player player;
    player.advance(0.1);
    auto pose = looks::PlayerPose(player.view, 0, false);
    emotes::Pose bow;
    bow.weight = 1;
    bow.body = {40, 0, 0};
    looks::BlendEmote(pose, bow);
    EXPECT_FALSE(pose.at("head").entityRelativeRotation);
    EXPECT_LT(turn(headInWorld(pose), glm::mat3(attachable::EulerZYX({40, 0, 0}))), 0.01f);
}

TEST(PlayerEmotes, ASwimmerKeepsTheirPoseAsAnEmoteBegins) {
    Player player;
    player.e.SetFlag(flag::Swimming);
    player.advance(0.6);
    const auto pose = looks::PlayerPose(player.view, 0, false);
    auto blended = pose;
    emotes::Pose emote;
    looks::BlendEmote(blended, emote);
    for (const char* bone : bones) {
        EXPECT_LT(turn(glm::mat3(local(pose, bone)), glm::mat3(local(blended, bone))), 0.05f) << bone;
    }
}

TEST(PlayerSwimming, AlreadyLiesFlatWhenItComesIntoView) {
    Entity swimmer;
    looks::SwimBlend blend;
    swimmer.crawling = true;
    blend.Reset(swimmer);
    EXPECT_EQ(blend.Sample(0), 1);
    EXPECT_EQ(blend.Sample(1), 1);
    swimmer.crawling = false;
    blend.Reset(swimmer);
    EXPECT_EQ(blend.Sample(0.5f), 0);
}
