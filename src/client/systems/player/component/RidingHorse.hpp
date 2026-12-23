#pragma once
#include "client/systems/player/component/DrivenVehicle.hpp"
#include "world/movement/VehiclePhysics.hpp"

namespace perlin::movement {
    using RidingHorse = DrivenVehicle<physics::vehicle::Horse, physics::vehicle::HorseInput>;
}
