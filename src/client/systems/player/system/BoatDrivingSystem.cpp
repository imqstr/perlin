#include "client/systems/player/system/BoatDrivingSystem.hpp"

namespace perlin::movement {
    void driveBoats(Query<ReadWrite<RidingBoat>> riders, Shared<Terrain> terrain,
                    Change<VehicleMoved> moved) {
        for (const auto [actor, boat] : riders.each()) {
            physics::vehicle::TickBoat(boat.vehicle, boat.steering, {}, *terrain->blocks);
            boat.history.record({.steering = boat.steering, .after = boat.vehicle});
            moved.put(actor);
        }
    }
}
