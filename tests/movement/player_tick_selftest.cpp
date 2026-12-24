#include "client/systems/player/component/bedrock/FreezeImmune.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/GlideBoostRequest.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/JumpStarted.hpp"
#include "client/systems/player/component/bedrock/MovingPlayer.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/bedrock/RiptideRequest.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "client/systems/player/component/bedrock/SpinAttack.hpp"
#include "client/systems/player/component/bedrock/StartingEffects.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "client/systems/player/component/shared/SetFlag.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/ArmorFlyEnabled.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/shared/FlightTap.hpp"
#include "client/systems/player/component/shared/FlightToggleEnabled.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"

#include <gtest/gtest.h>
#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {

    // Stone below y = 64, and one material above it.
    struct Plain : physics::World {
        enum class Above { Air, Water, PowderSnow } above = Above::Air;
        double ceiling = 0;
        int waterBottom = 0, waterTop = 1000;

        physics::BlockShape Query(int, int y, int) const override {
            physics::BlockShape shape;
            const bool low = ceiling > 0 && y == 65;
            if (y < 64 || low) {
                shape.isAir = false;
                shape.boxes.push_back({0, low ? ceiling : 0, 0, 1, 1, 1});
            } else if (above == Above::Water && y >= waterBottom && y < waterTop) {
                shape.isAir = false;
                shape.fluid = 1;
                shape.fluidDepth = 0;
            } else if (above == Above::PowderSnow) {
                shape.isAir = false;
                shape.powderSnow = true;
            }
            return shape;
        }
    };

    struct Player {
        Plain plain;
        entt::registry actors;
        entt::entity player = spawn(actors, MovingPlayer{});
        physics::State& state = actors.get<physics::State>(player);
        bool jump = false, sprint = false, immobile = false;
        float forward = 0;

        Player() {
            state.x = state.z = 0.5;
            state.y = 64;
            state.onGround = true;
            actors.emplace<Simulated>(player);
        }

        void tick() {
            actors.get<PreviousState>(player).state = state;
            actors.get<JumpInput>(player).update(jump);
            actors.get<SprintInput>(player).update(sprint);
            actors.get<StickInput>(player).forward = forward;
            setFlag<WasFlying>(actors, player, actors.all_of<Flying>(player));
            setFlag<Immobile>(actors, player, immobile);
            actors.ctx().insert_or_assign(Terrain{&plain});
            for (const auto systems : {bedrockMovement.immerse, bedrockMovement.sense, bedrockMovement.tick,
                                       bedrockMovement.prepare, bedrockMovement.travel}) {
                ecs::run(systems, actors);
            }
        }
        template <class T> bool is() const {
            return actors.all_of<T>(player);
        }
    };
}

TEST(PlayerTick, JumpsAndLands) {
    Player player;
    player.tick();
    EXPECT_TRUE(player.state.onGround) << "a player at rest stays on the ground";
    EXPECT_EQ(player.state.y, 64);
    player.jump = true;
    player.tick();
    EXPECT_TRUE(player.is<JumpStarted>()) << "the jump key takes off";
    EXPECT_GT(player.state.y, 64);
    player.jump = false;
    player.tick();
    EXPECT_FALSE(player.is<JumpStarted>()) << "a jump starts once";
    for (int i = 0; i < 20; ++i) {
        player.tick();
    }
    EXPECT_TRUE(player.state.onGround) << "landing ends the jump";
}

TEST(PlayerTick, TakingOffToFlyReportsTheJump) {
    Player player;
    player.actors.emplace<FlightToggleEnabled>(player.player);
    player.actors.emplace<FlightTap>(player.player);
    player.jump = true;
    player.tick();
    EXPECT_TRUE(player.is<Flying>());
    EXPECT_FLOAT_EQ(static_cast<float>(player.state.y), 64.42f) << "the player jumps off the ground";
    EXPECT_TRUE(player.is<JumpStarted>()) << "and the server hears of it";
}

TEST(PlayerTick, WaitsForMissingTerrain) {
    Player player;
    player.actors.remove<Simulated>(player.player);
    player.state.vy = 1;
    player.tick();
    EXPECT_EQ(player.state.y, 64) << "a player waits for missing terrain";
    EXPECT_EQ(player.state.vy, 0);
}

TEST(PlayerTick, PassengerSitsInTheSeat) {
    Player player;
    player.actors.emplace<Passenger>(player.player).seat = {3, 80, 4};
    player.tick();
    EXPECT_EQ(player.state.x, 3) << "a passenger sits in the seat";
    EXPECT_EQ(player.state.y, 80);
    EXPECT_EQ(player.state.z, 4);
    EXPECT_TRUE(player.state.onGround);
}

TEST(PlayerTick, LowCeilingForcesSneaking) {
    Player player;
    player.plain.ceiling = 0.7;
    player.tick();
    EXPECT_TRUE(player.is<Sneaking>()) << "a low ceiling makes the player sneak";
    EXPECT_TRUE(player.is<ForcedSneak>());
}

TEST(PlayerTick, DeepWaterCoversTheHead) {
    Player player;
    player.plain.above = Plain::Above::Water;
    player.tick();
    EXPECT_TRUE(player.is<TouchesWater>()) << "deep water covers the head";
    EXPECT_TRUE(player.is<HeadInWater>());
}

TEST(PlayerTick, WaterEndsAGlideInTheTickThatReachesIt) {
    Player player;
    player.plain.above = Plain::Above::Water;
    player.state.onGround = false;
    player.state.y = 64.45;
    player.actors.emplace<ArmorFlyEnabled>(player.player);
    player.actors.emplace<Gliding>(player.player);
    player.tick();
    EXPECT_FALSE(player.is<Gliding>());
}

TEST(PlayerTick, EyesFollowThePoseHalfwayEachTick) {
    Player player;
    player.plain.above = Plain::Above::Water;
    player.plain.waterTop = 65;
    player.forward = 1;
    player.tick();
    EXPECT_FALSE(player.is<HeadInWater>()) << "a standing head is above shallow water";
    player.actors.emplace<Swimming>(player.player);
    for (int i = 0; i < 3; ++i) {
        player.tick();
        EXPECT_FALSE(player.is<HeadInWater>()) << "the eyes sink slower than the body";
    }
    player.tick();
    EXPECT_TRUE(player.is<Swimming>());
    EXPECT_TRUE(player.is<HeadInWater>());
}

TEST(PlayerTick, AFlyerWhoClimbsInWaterKeepsSprinting) {
    Player player;
    player.plain.above = Plain::Above::Water;
    player.actors.emplace<Flying>(player.player);
    player.jump = player.sprint = true;
    player.forward = 1;
    for (int i = 0; i < 3; ++i) {
        player.tick();
        EXPECT_TRUE(player.is<Sprinting>());
    }
}

TEST(PlayerTick, WaterAboveTheBodyAloneDoesNotCoverTheHead) {
    Player player;
    player.plain.above = Plain::Above::Water;
    player.plain.waterBottom = 66;
    player.state.y = 64.45;
    player.state.onGround = false;
    player.tick();
    EXPECT_FALSE(player.is<HeadInWater>());
}

TEST(PlayerTick, PowderSnowFreezes) {
    Player player;
    player.plain.above = Plain::Above::PowderSnow;
    player.tick();
    const auto& freezing = player.actors.get<Freezing>(player.player);
    EXPECT_TRUE(freezing.rising) << "powder snow freezes the player";
    EXPECT_GT(freezing.strength, 0);
    player.actors.emplace<FreezeImmune>(player.player);
    player.tick();
    EXPECT_FALSE(freezing.rising) << "leather keeps the player warm";
    EXPECT_EQ(freezing.strength, 0);
}

TEST(PlayerTick, RiptideLaunchesOnce) {
    Player player;
    player.actors.get<NearbyMobs>(player.player).boxes.resize(2);
    player.actors.emplace<RiptideRequest>(player.player, 3);
    player.tick();
    EXPECT_TRUE(player.is<SpinStarted>()) << "a riptide trident launches the player";
    EXPECT_EQ(player.actors.get<SpinTargets>(player.player).boxes.size(), 2);
    EXPECT_TRUE(player.is<SpinAttack>()) << "the launch happens once";
    EXPECT_FALSE(player.is<RiptideRequest>());
}

TEST(PlayerTick, ImmobilePlayersAreNotLaunched) {
    Player player;
    player.immobile = true;
    player.actors.emplace<RiptideRequest>(player.player, 3);
    player.tick();
    EXPECT_FALSE(player.is<SpinStarted>()) << "the launch is not reported either";
    EXPECT_FALSE(player.is<SpinAttack>());
}

TEST(PlayerTick, RocketBoostsOnce) {
    Player player;
    player.actors.emplace<GlideBoostRequest>(player.player);
    player.actors.get<InputTick>(player.player).value = 7;
    player.tick();
    EXPECT_EQ(player.actors.get<StartingEffects>(player.player).effects.size(), 1)
        << "a rocket boosts the glide";
    player.tick();
    EXPECT_FALSE(player.is<StartingEffects>()) << "the boost is predicted once";
}
