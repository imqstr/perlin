#include "client/systems/player/system/java/FlightLandingSystem.hpp"

namespace perlin::movement {
    void landFlight(Query<Read<physics::State>, Has<Flying>, Without<Spectator>> flyers,
                    Change<Flying> flying, Change<Landed> landed) {
        for (const auto [actor, state] : flyers.each()) {
            if (state.onGround) {
                flying.remove(actor);
                landed.put(actor);
            }
        }
    }
}
