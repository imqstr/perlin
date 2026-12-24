#include "client/systems/player/system/bedrock/travel/TravelStartSystem.hpp"

namespace perlin::movement {
    void startTravel(Query<ReadWrite<physics::State>, Has<Simulated>, Maybe<Immobile>> actors,
                     Change<Travelling> travelling) {
        for (const auto [actor, state] : actors.each()) {
            if (actors.has<Immobile>(actor)) {
                state.vx = state.vy = state.vz = 0;
                continue;
            }
            const auto position = physics::PositionOf(state);
            state.x = position.x;
            state.y = position.y;
            state.z = position.z;
            physics::SetVelocity(state, physics::VelocityOf(state));
            travelling.put(actor);
        }
    }

    void waitForTerrain(Query<ReadWrite<physics::State>, Without<Simulated>> actors) {
        for (const auto [actor, state] : actors.each()) {
            state.vx = state.vy = state.vz = 0;
        }
    }
}
