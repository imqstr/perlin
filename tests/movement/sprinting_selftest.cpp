#include "client/systems/player/component/bedrock/MoveAttempt.hpp"
#include "client/systems/player/component/shared/Blind.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/bedrock/ItemUseSlowdown.hpp"
#include "client/systems/player/component/bedrock/Jumping.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/bedrock/SprintRequest.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchInput.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {

    // A player who stands on the ground in the open.
    struct Runner {
        entt::registry actors;
        entt::entity player = spawn(actors, MovingPlayer{});
        physics::State& state = actors.get<physics::State>(player);
        Headroom& headroom = actors.emplace<Headroom>(player, Headroom::Standing);
        float forward = 0.0f;
        bool key = false, sneak = false, jump = false;

        Runner() {
            state.onGround = true;
        }

        void tick(int ticks = 1) {
            for (int i = 0; i < ticks; ++i) {
                actors.get<StickInput>(player).forward = forward;
                actors.get<SprintInput>(player).update(key);
                actors.get<SneakInput>(player).update(sneak);
                actors.get<JumpInput>(player).update(jump);
                ecs::run(bedrockMovement.tick, actors);
            }
        }
        void push(float stick) {
            forward = stick;
            tick();
        }
        void sprint() {
            forward = 1.0f;
            key = true;
            tick();
        }
        void doublePush(int pause) {
            push(1.0f);
            forward = 0.0f;
            tick(pause);
            push(1.0f);
        }
        bool sprinting() const {
            return actors.all_of<Sprinting>(player);
        }
        bool requested(SprintRequest wanted) const {
            const auto* request = actors.try_get<SprintRequest>(player);
            return request && *request == wanted;
        }
    };

    template <class Flag> void checkFlagPrevents(const char* what) {
        Runner runner;
        runner.actors.emplace<Flag>(runner.player);
        runner.sprint();
        EXPECT_FALSE(runner.sprinting()) << what;
    }
}

TEST(Sprinting, KeyStartsItWhileRunning) {
    Runner runner;
    runner.key = true;
    runner.tick();
    EXPECT_FALSE(runner.sprinting()) << "the key alone does not start a sprint";
    runner.push(1.0f);
    EXPECT_TRUE(runner.sprinting()) << "running with the key held sprints";
    EXPECT_TRUE(runner.requested(SprintRequest::Start)) << "the start is reported to the server";
    runner.key = false;
    runner.tick();
    EXPECT_TRUE(runner.sprinting()) << "the sprint goes on without the key and is reported once";
    EXPECT_FALSE(runner.actors.all_of<SprintRequest>(runner.player));
    runner.push(0.0f);
    EXPECT_FALSE(runner.sprinting()) << "stopping ends the sprint";
    EXPECT_TRUE(runner.requested(SprintRequest::Stop));
}

TEST(Sprinting, DoublePushStartsIt) {
    Runner runner;
    runner.doublePush(3);
    EXPECT_TRUE(runner.sprinting()) << "a double push forward sprints";
    Runner slow;
    slow.doublePush(10);
    EXPECT_FALSE(slow.sprinting()) << "two pushes far apart do not sprint";
    Runner airborne;
    airborne.state.onGround = false;
    airborne.doublePush(3);
    EXPECT_FALSE(airborne.sprinting()) << "a double push in the air does not sprint";
}

TEST(Sprinting, HungerBlindnessAndItemUsePreventIt) {
    checkFlagPrevents<Hungry>("a hungry player does not sprint");
    checkFlagPrevents<Blind>("a blind player does not start to sprint");
    checkFlagPrevents<ItemUseSlowdown>("a player who uses an item does not sprint");
}

TEST(Sprinting, ItemUseInterruptsIt) {
    Runner runner;
    runner.sprint();
    runner.actors.emplace<ItemUseSlowdown>(runner.player);
    runner.tick();
    EXPECT_FALSE(runner.sprinting()) << "using an item ends the sprint";
    runner.actors.remove<ItemUseSlowdown>(runner.player);
    runner.tick();
    EXPECT_TRUE(runner.sprinting()) << "the held key starts it again afterwards";
}

TEST(Sprinting, WallsEndIt) {
    Runner runner;
    runner.sprint();
    runner.actors.emplace<MoveAttempt>(runner.player,
                                       MoveAttempt{.x = 0.2f, .fromX = static_cast<float>(runner.state.x)});
    runner.tick();
    EXPECT_FALSE(runner.sprinting()) << "running into a wall ends the sprint";
}

TEST(Sprinting, SwimmingUpEndsIt) {
    Runner runner;
    runner.actors.emplace<TouchesWater>(runner.player);
    runner.sprint();
    runner.jump = true;
    runner.tick();
    EXPECT_TRUE(runner.sprinting()) << "the jump key counts from the next tick on";
    runner.actors.emplace<Jumping>(runner.player);
    runner.tick();
    EXPECT_FALSE(runner.sprinting()) << "swimming up ends the sprint";
}

TEST(Sprinting, StartThatEndsAtOnceIsReported) {
    Runner runner;
    runner.actors.emplace<TouchesWater>(runner.player);
    runner.actors.emplace<HeadInWater>(runner.player);
    runner.actors.emplace<Jumping>(runner.player);
    runner.sprint();
    EXPECT_FALSE(runner.sprinting()) << "nobody sprints while swimming up";
    EXPECT_TRUE(runner.requested(SprintRequest::StartAndStop))
        << "the server learns of the start and the end";
    EXPECT_TRUE(runner.actors.all_of<Swimming>(runner.player)) << "the wish to sprint starts the swim";
    runner.tick();
    EXPECT_TRUE(runner.sprinting()) << "a swimmer sprints although the jump key is held";
    EXPECT_TRUE(runner.requested(SprintRequest::Start));
}

TEST(Sprinting, SwimmerWhoUsesAnItemStopsATickLater) {
    Runner runner;
    runner.actors.emplace<TouchesWater>(runner.player);
    runner.actors.emplace<HeadInWater>(runner.player);
    runner.sprint();
    ASSERT_TRUE(runner.actors.all_of<Swimming>(runner.player));
    runner.actors.emplace<ItemUseSlowdown>(runner.player);
    runner.tick();
    EXPECT_FALSE(runner.actors.all_of<Swimming>(runner.player)) << "the slowed player stops swimming";
    EXPECT_TRUE(runner.sprinting()) << "the sprint of a swimmer only ends out of the water";
    runner.tick();
    EXPECT_FALSE(runner.sprinting());
}

TEST(Sprinting, CrawlingEndsIt) {
    Runner runner;
    runner.sprint();
    runner.headroom = Headroom::Crawling;
    runner.tick();
    EXPECT_TRUE(runner.actors.all_of<Crawling>(runner.player)) << "a crawling player does not sprint";
    EXPECT_FALSE(runner.sprinting());
    EXPECT_TRUE(runner.requested(SprintRequest::Stop)) << "the end is reported to the server";
    runner.tick();
    EXPECT_FALSE(runner.actors.all_of<SprintRequest>(runner.player)) << "a refused start is not reported";
}

TEST(Sprinting, TouchButtonEndsItsOwnSprint) {
    Runner runner;
    runner.actors.emplace<TouchInput>(runner.player);
    runner.sprint();
    runner.key = false;
    runner.tick();
    EXPECT_FALSE(runner.sprinting()) << "on touch, releasing the button ends the sprint it started";
    runner.forward = 0.0f;
    runner.tick(10);
    runner.doublePush(3);
    runner.tick();
    EXPECT_TRUE(runner.sprinting()) << "on touch, a double push sprints without the button";
}

TEST(Sprinting, ServerStopIsNotReportedBack) {
    Runner runner;
    runner.sprint();
    runner.actors.remove<Sprinting>(runner.player);
    runner.push(0.0f);
    EXPECT_FALSE(runner.actors.all_of<SprintRequest>(runner.player))
        << "a stop from the server is not reported back";
}
