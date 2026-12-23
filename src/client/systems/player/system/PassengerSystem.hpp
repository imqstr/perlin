#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void seatPassengers(Query<ReadWrite<physics::State>, Read<Passenger>> passengers, Change<Flying> flying);
}
