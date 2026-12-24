#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Passenger.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void seatPassengers(Query<ReadWrite<physics::State>, Read<Passenger>> passengers, Change<Flying> flying);
}
