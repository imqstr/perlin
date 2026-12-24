#pragma once
#include "client/systems/player/component/java/BoatDriver.hpp"
#include "client/systems/player/component/java/BoatPassenger.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "client/systems/player/component/java/RowedBoat.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/Vehicle.hpp"
#include "client/systems/player/component/java/VehicleMove.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void boardBoats(Query<Read<JavaVehicle>, Maybe<Immobile>> riders, Change<BoatPassenger> passengers,
                    Change<BoatDriver> drivers);
    void leaveJavaBoats(Query<Read<RowedBoat>, Without<BoatDriver>> left, Change<RowedBoat> rowed);

    // 1.12.2 rows on from its own position until the server corrects it.
    void takeJava1122Oars(Query<Read<JavaVehicle>, Has<BoatDriver>, Maybe<RowedBoat>> drivers,
                          Shared<JavaTerrain> terrain, Change<RowedBoat> rowed);
    void takeJava1201Oars(Query<Read<JavaVehicle>, Has<BoatDriver>, Maybe<RowedBoat>> drivers,
                          Change<RowedBoat> rowed);

    // Drag, gravity and buoyancy.
    void floatJava1122Boats(Query<ReadWrite<RowedBoat>> boats, Shared<JavaTerrain> terrain);
    void pushJava1201Boats(Query<ReadWrite<RowedBoat>> boats, Shared<JavaTerrain> terrain);
    void floatJava1201Boats(Query<ReadWrite<RowedBoat>, Read<JavaVehicle>> boats,
                            Shared<JavaTerrain> terrain);

    void rowJavaBoats(Query<ReadWrite<RowedBoat>, Read<JavaVehicle>> boats);

    // The world border acts on the player in 1.12.2 and on the boat in 1.20.1.
    void moveJava1122Boats(Query<ReadWrite<RowedBoat>, Read<physics::State>, ReadWrite<BorderSide>> boats,
                           Shared<JavaTerrain> terrain);
    void moveJava1201Boats(Query<ReadWrite<RowedBoat>> boats, Shared<JavaTerrain> terrain);

    void dropLostJava1201Boats(Query<Read<RowedBoat>> boats, Change<RowedBoat> rowed);
    void reportJavaBoats(Query<Read<RowedBoat>, Read<JavaVehicle>> boats, Change<VehicleMove> moves);
}
