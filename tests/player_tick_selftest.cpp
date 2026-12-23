#include "client/systems/player/component/bedrock/FreezeImmune.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/GlideBoostRequest.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/bedrock/JumpGait.hpp"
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
#include "client/systems/player/component/shared/Terrain.hpp"
#include "client/systems/player/component/bedrock/TouchesWater.hpp"
#include "client/systems/player/system/bedrock/MovementTick.hpp"

#include <cstdio>
#include <entt/entity/registry.hpp>

using namespace perlin;
using namespace perlin::movement;

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    // Stone below y = 64, and one material above it.
    struct Plain : physics::World {
        enum class Above { Air, Water, PowderSnow } above = Above::Air;
        double ceiling = 0;

        physics::BlockShape Query(int, int y, int) const override {
            physics::BlockShape shape;
            const bool low = ceiling > 0 && y == 65;
            if (y < 64 || low) {
                shape.isAir = false;
                shape.boxes.push_back({0, low ? ceiling : 0, 0, 1, 1, 1});
            } else if (above == Above::Water) {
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
        bool jump = false, immobile = false;

        Player() {
            state.x = state.z = 0.5;
            state.y = 64;
            state.onGround = true;
            actors.emplace<Simulated>(player);
        }

        void tick() {
            actors.get<PreviousState>(player).state = state;
            actors.get<JumpInput>(player).update(jump);
            setFlag<Immobile>(actors, player, immobile);
            actors.ctx().insert_or_assign(Terrain{&plain});
            for (const auto systems : {bedrockMovement.sense, bedrockMovement.tick, bedrockMovement.prepare,
                                       bedrockMovement.travel}) {
                ecs::run(systems, actors);
            }
        }
        template <class T> bool is() const {
            return actors.all_of<T>(player);
        }
    };
}

int main() {
    {
        Player player;
        player.tick();
        check(player.state.onGround && player.state.y == 64 && !player.is<JumpGait>(),
              "a player at rest stays on the ground");
        player.jump = true;
        player.tick();
        check(player.is<JumpStarted>() && player.state.y > 64, "the jump key takes off");
        player.jump = false;
        player.tick();
        check(!player.is<JumpStarted>(), "a jump starts once");
        for (int i = 0; i < 20; ++i) {
            player.tick();
        }
        check(player.state.onGround && !player.is<JumpGait>(), "landing ends the jump");
    }
    {
        Player player;
        player.actors.remove<Simulated>(player.player);
        player.state.vy = 1;
        player.tick();
        check(player.state.y == 64 && player.state.vy == 0, "a player waits for missing terrain");
    }
    {
        Player player;
        player.actors.emplace<Passenger>(player.player).seat = {3, 80, 4};
        player.tick();
        check(player.state.x == 3 && player.state.y == 80 && player.state.z == 4 && player.state.onGround,
              "a passenger sits in the seat");
    }
    {
        Player player;
        player.plain.ceiling = 0.7;
        player.tick();
        check(player.is<Sneaking>() && player.is<ForcedSneak>(), "a low ceiling makes the player sneak");
    }
    {
        Player player;
        player.plain.above = Plain::Above::Water;
        player.tick();
        check(player.is<TouchesWater>() && player.is<HeadInWater>(), "deep water covers the head");
    }
    {
        Player player;
        player.plain.above = Plain::Above::PowderSnow;
        player.tick();
        const auto& freezing = player.actors.get<Freezing>(player.player);
        check(freezing.rising && freezing.strength > 0, "powder snow freezes the player");
        player.actors.emplace<FreezeImmune>(player.player);
        player.tick();
        check(!freezing.rising && freezing.strength == 0, "leather keeps the player warm");
    }
    {
        Player player;
        player.actors.get<NearbyMobs>(player.player).boxes.resize(2);
        player.actors.emplace<RiptideRequest>(player.player, 3);
        player.tick();
        check(player.is<SpinStarted>() && player.actors.get<SpinTargets>(player.player).boxes.size() == 2,
              "a riptide trident launches the player");
        check(player.is<SpinAttack>() && !player.is<RiptideRequest>(), "the launch happens once");
    }
    {
        Player player;
        player.immobile = true;
        player.actors.emplace<RiptideRequest>(player.player, 3);
        player.tick();
        check(!player.is<SpinStarted>() && !player.is<SpinAttack>(),
              "an immobile player is not launched and does not report it");
    }
    {
        Player player;
        player.actors.emplace<GlideBoostRequest>(player.player);
        player.actors.get<InputTick>(player.player).value = 7;
        player.tick();
        check(player.actors.get<StartingEffects>(player.player).effects.size() == 1,
              "a rocket boosts the glide");
        player.tick();
        check(!player.is<StartingEffects>(), "the boost is predicted once");
    }

    std::puts(failures ? "player tick selftest FAILED" : "player tick selftest ok");
    return failures ? 1 : 0;
}
