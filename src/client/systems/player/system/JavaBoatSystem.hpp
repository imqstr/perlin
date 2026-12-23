#pragma once
#include "client/systems/player/component/BoatDriver.hpp"
#include "client/systems/player/component/BoatPassenger.hpp"
#include "client/systems/player/component/Immobile.hpp"
#include "client/systems/player/component/JavaTerrain.hpp"
#include "client/systems/player/component/JavaVehicle.hpp"
#include "client/systems/player/component/RowedBoat.hpp"
#include "client/systems/player/component/VehicleMove.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void boardBoats(Query<Read<JavaVehicle>, Maybe<Immobile>> riders, Change<BoatPassenger> passengers,
                    Change<BoatDriver> drivers);

    void rowJava1122Boats(Query<Read<physics::State>, Read<JavaVehicle>, ReadWrite<BorderSide>,
                                Has<BoatDriver>, Maybe<RowedBoat1122>>
                              drivers,
                          Query<Read<RowedBoat1122>, Without<BoatDriver>> left, Shared<JavaTerrain> terrain,
                          Change<RowedBoat1122> rowed, Change<VehicleMove> moves);
    void rowJava1201Boats(Query<Read<JavaVehicle>, Has<BoatDriver>, Maybe<RowedBoat1201>> drivers,
                          Query<Read<RowedBoat1201>, Without<BoatDriver>> left, Shared<JavaTerrain> terrain,
                          Change<RowedBoat1201> rowed, Change<VehicleMove> moves);
}
