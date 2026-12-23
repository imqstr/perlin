#pragma once
#include "client/systems/player/component/BoatPassenger.hpp"
#include "client/systems/player/component/Immobile.hpp"
#include "client/systems/player/component/JavaVehicle.hpp"
#include "client/systems/player/component/Passenger.hpp"
#include "client/systems/player/component/RowedBoat.hpp"
#include "client/systems/player/component/VehicleMove.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    takeSeats(Query<ReadWrite<physics::State>, Read<Passenger>, Without<BoatPassenger, Immobile>> riders);
    void sitInJava1122Boats(Query<ReadWrite<physics::State>, Read<JavaVehicle>, Has<BoatPassenger>,
                                  Without<Immobile>, Maybe<VehicleMove>>
                                riders);
    void sitInJava1201Boats(Query<ReadWrite<physics::State>, Read<JavaVehicle>, Has<BoatPassenger>,
                                  Without<Immobile>, Maybe<RowedBoat1201, VehicleMove>>
                                riders);
}
