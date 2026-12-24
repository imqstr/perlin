#include "client/systems/player/system/bedrock/travel/TravelTypeSystem.hpp"

namespace perlin::movement {
    void chooseTravelType(
        Query<Read<physics::State>, Has<Travelling>, Without<HeldByTeleport>, Maybe<Gliding, WasFlying>>
            actors,
        Change<WaterTravel> water, Change<LavaTravel> lava, Change<GlideTravel> glide,
        Change<FlightTravel> flight, Change<WalkTravel> walk) {
        for (const auto [actor, state] : actors.each()) {
            if (actors.has<WasFlying>(actor)) {
                flight.put(actor);
            } else if (state.inWater) {
                water.put(actor);
            } else if (state.inLava) {
                lava.put(actor);
            } else if (actors.has<Gliding>(actor)) {
                glide.put(actor);
            } else {
                walk.put(actor);
            }
        }
    }
}
