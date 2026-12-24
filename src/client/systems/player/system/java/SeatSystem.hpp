#pragma once
#include "client/systems/player/component/shared/Passenger.hpp"
#include "client/systems/player/component/java/BoatPassenger.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "client/systems/player/component/java/RowedBoat.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "client/systems/player/component/java/VehicleMove.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void
    takeSeats(Query<ReadWrite<physics::State>, Read<Passenger>, Without<BoatPassenger, Immobile>> riders);
    void sitInJava1122Boats(Query<ReadWrite<physics::State>, Read<JavaVehicle>, Has<BoatPassenger>,
                                  Without<Immobile>, Maybe<VehicleMove>>
                                riders);
    void sitInJava1201Boats(Query<ReadWrite<physics::State>, Read<JavaVehicle>, Has<BoatPassenger>,
                                  Without<Immobile>, Maybe<RowedBoat, VehicleMove>>
                                riders);
}
