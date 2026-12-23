#include "client/systems/player/system/HorseDrivingSystem.hpp"

namespace perlin::movement {
    void driveHorses(Query<ReadWrite<RidingHorse>> riders, Shared<Terrain> terrain,
                     Change<VehicleMoved> moved) {
        for (const auto [actor, horse] : riders.each()) {
            physics::vehicle::TickHorse(horse.vehicle, horse.steering, *terrain->blocks);
            horse.history.record({.steering = horse.steering, .after = horse.vehicle});
            moved.put(actor);
        }
    }
}
