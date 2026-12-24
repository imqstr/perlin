#include "client/systems/player/component/bedrock/BreathBlock.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/shared/Hungry.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/bedrock/OpenAbove.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/bedrock/SwimRequest.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/bedrock/TouchInput.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {

    // A player under water who sprints forward.
    struct Diver {
        entt::registry actors;
        entt::entity player = spawn(actors, MovingPlayer{});
        physics::State& state = actors.get<physics::State>(player);
        Headroom& headroom = actors.emplace<Headroom>(player, Headroom::Standing);
        StickInput& stick = actors.get<StickInput>(player);

        Diver() {
            state.inWater = true;
            stick.forward = 1.0f;
            holdSprint(true);
            actors.emplace<TouchesWater>(player);
            actors.emplace<HeadInWater>(player);
        }

        void holdSprint(bool held) {
            actors.get<SprintInput>(player).update(held);
        }
        void lookUp(float degrees = 60.0f) {
            actors.get<Look>(player).pitch = degrees;
        }
        void tick() {
            ecs::run(bedrockMovement.tick, actors);
        }
        bool swimming() const {
            return actors.all_of<Swimming>(player);
        }
        bool blocked() const {
            return actors.all_of<SwimBlocked>(player);
        }
        bool requested(SwimRequest wanted) const {
            const auto* request = actors.try_get<SwimRequest>(player);
            return request && *request == wanted;
        }
    };

    template <class Setup> void checkNeeds(Setup without, const char* what) {
        Diver diver;
        without(diver);
        diver.tick();
        EXPECT_FALSE(diver.swimming()) << what;
    }

    template <class Event> void checkEnds(Event event, const char* what) {
        Diver diver;
        diver.tick();
        event(diver);
        diver.tick();
        EXPECT_FALSE(diver.swimming()) << what;
        EXPECT_TRUE(diver.requested(SwimRequest::Stop)) << what;
    }
}

TEST(Swimming, SprintingUnderWaterStartsIt) {
    Diver diver;
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "sprinting under water starts to swim";
    EXPECT_TRUE(diver.requested(SwimRequest::Start)) << "the start is reported to the server";
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "the start is reported once";
    EXPECT_FALSE(diver.actors.all_of<SwimRequest>(diver.player));
    diver.holdSprint(false);
    diver.actors.remove<HeadInWater>(diver.player);
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "a swimmer who surfaces keeps swimming while they move";
}

TEST(Swimming, NeedsDepthAndASprint) {
    checkNeeds(
        [](Diver& diver) {
            diver.actors.remove<HeadInWater>(diver.player);
        },
        "wading does not start to swim");
    checkNeeds(
        [](Diver& diver) {
            diver.holdSprint(false);
        },
        "sinking does not start to swim");
    checkNeeds(
        [](Diver& diver) {
            diver.lookUp();
            diver.actors.emplace<OpenAbove>(diver.player);
        },
        "looking up at the surface does not start to swim");
}

TEST(Swimming, LookingUpInDeepWaterStartsIt) {
    Diver diver;
    diver.lookUp();
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "looking up in deep water starts to swim";
}

TEST(Swimming, EndsWithMovementWaterOrFood) {
    checkEnds(
        [](Diver& diver) {
            diver.stick.forward = 0.0f;
        },
        "a swimmer who stops moving stands up");
    checkEnds(
        [](Diver& diver) {
            diver.actors.remove<TouchesWater>(diver.player);
        },
        "leaving the water ends the swim");
    checkEnds(
        [](Diver& diver) {
            diver.actors.emplace<Hungry>(diver.player);
        },
        "a hungry swimmer stands up");
}

TEST(Swimming, LookingUpOutOfTheWaterEndsIt) {
    checkEnds(
        [](Diver& diver) {
            diver.actors.emplace<BreathBlock>(diver.player, BreathBlock::Air);
            diver.lookUp(34.0f);
        },
        "a swimmer who looks up steeply above the surface stands up");
    Diver diver;
    diver.tick();
    diver.lookUp();
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "under water they keep swimming";
    diver.actors.emplace<BreathBlock>(diver.player, BreathBlock::Air);
    diver.lookUp(32.0f);
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "a flatter look keeps swimming along the surface";
    diver.lookUp(-60.0f);
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "looking down keeps swimming";
}

TEST(Swimming, ReleasingTheTouchSprintButtonEndsIt) {
    checkEnds(
        [](Diver& diver) {
            diver.actors.emplace<TouchInput>(diver.player);
            diver.holdSprint(false);
        },
        "a swimmer on touch who releases the sprint button stands up");
}

TEST(Swimming, FlyingPlayersDoNotSwim) {
    Diver diver;
    diver.actors.emplace<Flying>(diver.player);
    diver.actors.emplace<WasFlying>(diver.player);
    diver.tick();
    EXPECT_FALSE(diver.swimming()) << "a flying player does not start to swim";
}

TEST(Swimming, MountingEndsIt) {
    Diver diver;
    diver.tick();
    diver.actors.emplace<Passenger>(diver.player);
    diver.tick();
    EXPECT_FALSE(diver.swimming()) << "mounting ends the swim";
}

TEST(Swimming, ServerStopIsNotReportedBack) {
    Diver diver;
    diver.tick();
    diver.actors.remove<Swimming>(diver.player);
    diver.actors.remove<HeadInWater>(diver.player);
    diver.tick();
    EXPECT_FALSE(diver.actors.all_of<SwimRequest>(diver.player))
        << "a stop from the server is not reported back";
}

TEST(Swimming, LowFloodedGapForcesIt) {
    Diver diver;
    diver.actors.remove<HeadInWater>(diver.player);
    diver.stick.forward = 0.0f;
    diver.headroom = Headroom::Crawling;
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "a low flooded gap forces the player to swim";
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "a swimmer in a low gap does not stand up when they stop moving";
}

TEST(Swimming, SneakingGapNeedsForwardMotion) {
    Diver diver;
    diver.tick();
    diver.headroom = Headroom::Sneaking;
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "a swimmer who pushes on passes a sneaking gap";
    EXPECT_FALSE(diver.blocked());
    diver.stick.forward = 0.0f;
    diver.tick();
    EXPECT_FALSE(diver.swimming()) << "a swimmer who lets go in a sneaking gap stops";
    EXPECT_TRUE(diver.blocked());
    EXPECT_TRUE(diver.actors.all_of<ForcedSneak>(diver.player)) << "they sneak instead";
    diver.stick.forward = 1.0f;
    diver.headroom = Headroom::Standing;
    diver.tick();
    EXPECT_TRUE(diver.swimming()) << "they swim again in the open";
    EXPECT_FALSE(diver.blocked());
    EXPECT_FALSE(diver.actors.all_of<ForcedSneak>(diver.player));
}
