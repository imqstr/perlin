#include "client/systems/player/component/shared/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/bedrock/Climbing.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/GlideRequest.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/Instabuild.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {

    // A player in the air who wears a working elytra.
    struct Flight {
        entt::registry actors;
        entt::entity player = actors.create();
        physics::State& state = actors.emplace<physics::State>(player);

        Flight() {
            actors.emplace<ArmorFlyEnabled>(player);
        }

        void tick(JumpInput jump = {}) {
            actors.emplace_or_replace<JumpInput>(player, jump);
            ecs::run(bedrockMovement.tick, actors);
        }
        void press() {
            tick({.held = true, .pressed = true});
        }
        void hold(int ticks) {
            for (int i = 0; i < ticks; ++i) {
                tick({.held = true});
            }
        }
        bool gliding() const {
            return actors.all_of<Gliding>(player);
        }
        bool requested(GlideRequest wanted) const {
            const auto* request = actors.try_get<GlideRequest>(player);
            return request && *request == wanted;
        }
        bool lifting() const {
            const auto* glide = actors.try_get<Gliding>(player);
            return glide && glide->lifting;
        }
    };

    template <class Flag> void checkFlagPrevents(const char* what) {
        Flight flight;
        flight.actors.emplace<Flag>(flight.player);
        flight.press();
        EXPECT_FALSE(flight.gliding()) << what;
        flight.actors.remove<Flag>(flight.player);
        flight.press();
        flight.actors.emplace<Flag>(flight.player);
        flight.tick();
        EXPECT_FALSE(flight.gliding()) << what;
    }
}

TEST(Gliding, JumpingInTheAirStartsAGlide) {
    Flight flight;
    flight.tick();
    EXPECT_FALSE(flight.gliding()) << "falling alone does not start a glide";
    flight.press();
    EXPECT_TRUE(flight.gliding()) << "jumping in the air starts a glide";
    EXPECT_TRUE(flight.requested(GlideRequest::Start)) << "the start is reported to the server";
    flight.hold(1);
    EXPECT_FALSE(flight.requested(GlideRequest::Start)) << "the start is reported once";
}

TEST(Gliding, AStopFromTheServerIsNotReported) {
    Flight flight;
    flight.press();
    flight.actors.remove<Gliding>(flight.player);
    flight.tick();
    EXPECT_FALSE(flight.requested(GlideRequest::Stop)) << "a stop from the server is not reported back";
}

TEST(Gliding, AJumpFromTheGroundDoesNotGlide) {
    Flight flight;
    flight.state.onGround = true;
    flight.press();
    EXPECT_FALSE(flight.gliding()) << "a jump from the ground does not start a glide";
    flight.state.onGround = false;
    flight.hold(1);
    EXPECT_FALSE(flight.gliding()) << "a key held since the ground does not start a glide";
}

TEST(Gliding, LandingOrWaterEndsTheGlide) {
    Flight flight;
    flight.press();
    flight.state.onGround = true;
    flight.tick();
    EXPECT_FALSE(flight.gliding()) << "landing ends the glide";
    EXPECT_TRUE(flight.requested(GlideRequest::Stop)) << "landing is reported to the server";
    flight.state.onGround = false;
    flight.press();
    flight.actors.emplace<TouchesWater>(flight.player);
    flight.tick();
    EXPECT_FALSE(flight.gliding()) << "water ends the glide";
}

TEST(Gliding, ALaterJumpEndsTheGlide) {
    Flight flight;
    flight.press();
    flight.hold(9);
    flight.press();
    EXPECT_TRUE(flight.gliding()) << "an early second jump is ignored";
    flight.press();
    EXPECT_FALSE(flight.gliding()) << "a later jump ends the glide";
    flight.press();
    EXPECT_TRUE(flight.gliding()) << "the next jump starts a new glide";
}

TEST(Gliding, CreativeGlidersClimbWhileJumpIsHeld) {
    Flight flight;
    flight.actors.emplace<Instabuild>(flight.player);
    flight.press();
    flight.hold(10);
    EXPECT_FALSE(flight.lifting()) << "a creative glide does not climb at once";
    flight.press();
    EXPECT_TRUE(flight.gliding()) << "a creative glider climbs while jump is held";
    EXPECT_TRUE(flight.lifting());
    flight.tick();
    EXPECT_TRUE(flight.gliding()) << "releasing jump stops the climb, not the glide";
    EXPECT_FALSE(flight.lifting());
}

TEST(Gliding, NeedsAnElytra) {
    {
        Flight flight;
        flight.press();
        flight.actors.remove<ArmorFlyEnabled>(flight.player);
        flight.tick();
        EXPECT_FALSE(flight.gliding()) << "losing the elytra ends the glide";
        flight.press();
        EXPECT_FALSE(flight.gliding()) << "a glide needs an elytra";
    }
    checkFlagPrevents<Flying>("creative flight and gliding exclude each other");
    checkFlagPrevents<Passenger>("a passenger does not glide");
    checkFlagPrevents<Climbing>("a climbing player does not glide");
}
