#pragma once
#include "client/systems/player/component/DrivenVehicle.hpp"
#include "world/movement/VehiclePhysics.hpp"

namespace perlin::movement {
    using RidingBoat = DrivenVehicle<physics::vehicle::Boat, physics::vehicle::BoatInput>;
}
