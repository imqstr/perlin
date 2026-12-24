#include "client/systems/player/system/bedrock/TravelSystem.hpp"

namespace perlin::movement {
    namespace {
        constexpr int kJumpDelay = 9;
    }

    void
    travel(Query<ReadWrite<physics::State>, Read<physics::Input>, Read<physics::Attributes>, Has<Simulated>>
               actors,
           Shared<Terrain> terrain, Change<JumpStarted> jumps) {
        jumps.clear();
        for (const auto [actor, state, input, attributes] : actors.each()) {
            const bool couldJump = state.jumpDelay == 0;
            const bool jumped = physics::Step(state, input, attributes, *terrain->blocks);
            if (jumped || (couldJump && state.jumpDelay == kJumpDelay)) {
                jumps.put(actor);
            }
        }
    }

    void waitForTerrain(Query<ReadWrite<physics::State>, Without<Simulated>> actors) {
        for (const auto [actor, state] : actors.each()) {
            state.vx = state.vy = state.vz = 0;
        }
    }
}
