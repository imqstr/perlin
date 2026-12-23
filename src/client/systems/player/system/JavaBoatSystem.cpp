#include "client/systems/player/system/JavaBoatSystem.hpp"

#include "network/java/JavaMovement.hpp"

namespace perlin::movement {
    namespace {
        template <class Boat> bool rows(const Boat* boat, const JavaVehicle& vehicle) {
            return boat && boat->runtime == vehicle.runtime && boat->spawn == vehicle.spawn;
        }
    }

    void boardBoats(Query<Read<JavaVehicle>, Maybe<Immobile>> riders, Change<BoatPassenger> passengers,
                    Change<BoatDriver> drivers) {
        passengers.clear();
        drivers.clear();
        for (const auto [actor, vehicle] : riders.each()) {
            passengers.set(actor, vehicle.boat());
            drivers.set(actor, vehicle.boat() && vehicle.driven && !riders.has<Immobile>(actor));
        }
    }

    void rowJava1122Boats(Query<Read<physics::State>, Read<JavaVehicle>, ReadWrite<BorderSide>,
                                Has<BoatDriver>, Maybe<RowedBoat1122>>
                              drivers,
                          Query<Read<RowedBoat1122>, Without<BoatDriver>> left, Shared<JavaTerrain> terrain,
                          Change<RowedBoat1122> rowed, Change<VehicleMove> moves) {
        for (const auto [actor, boat] : left.each()) {
            rowed.remove(actor);
        }
        for (const auto [actor, state, vehicle, side] : drivers.each()) {
            const auto* known = drivers.find<RowedBoat1122>(actor);
            const bool boarded = !rows(known, vehicle);
            RowedBoat1122 next = boarded ? RowedBoat1122{vehicle.runtime, vehicle.spawn} : *known;
            auto& boat = next.boat;
            if (boarded) {
                boat.vx = vehicle.velocity.x;
                boat.vy = vehicle.velocity.y;
                boat.vz = vehicle.velocity.z;
            }
            if (boarded || next.corrections != vehicle.corrections) {
                next.corrections = vehicle.corrections;
                boat.x = vehicle.position.x;
                boat.y = vehicle.position.y;
                boat.z = vehicle.position.z;
                boat.yaw = vehicle.yaw;
                boat.pitch = vehicle.pitch;
                boat.onGround = vehicle.onGround;
                boat.medium = physics::java1122::SenseBoat(boat, *terrain->blocks).medium;
            }
            const auto& keys = vehicle.steering;
            const physics::java1122::BoatControls rowing{keys.left, keys.right, keys.forward, keys.back};
            physics::java1122::TickBoat(boat, rowing, terrain->around(state, side));
            moves.put(actor, {.position = {boat.x, boat.y, boat.z},
                              .velocity = {boat.vx, boat.vy, boat.vz},
                              .yaw = boat.yaw,
                              .pitch = boat.pitch,
                              .onGround = boat.onGround,
                              .paddles = rowing.Paddles()});
            rowed.put(actor, next);
        }
    }

    void rowJava1201Boats(Query<Read<JavaVehicle>, Has<BoatDriver>, Maybe<RowedBoat1201>> drivers,
                          Query<Read<RowedBoat1201>, Without<BoatDriver>> left, Shared<JavaTerrain> terrain,
                          Change<RowedBoat1201> rowed, Change<VehicleMove> moves) {
        for (const auto [actor, boat] : left.each()) {
            rowed.remove(actor);
        }
        for (const auto [actor, vehicle] : drivers.each()) {
            const auto* known = drivers.find<RowedBoat1201>(actor);
            RowedBoat1201 next =
                rows(known, vehicle) ? *known : RowedBoat1201{vehicle.runtime, vehicle.spawn};

            physics::State boat;
            boat.x = vehicle.position.x;
            boat.y = vehicle.position.y;
            boat.z = vehicle.position.z;
            boat.vx = vehicle.velocity.x;
            boat.vy = vehicle.velocity.y;
            boat.vz = vehicle.velocity.z;
            boat.yaw = vehicle.yaw;
            boat.onGround = vehicle.onGround;
            const auto& keys = vehicle.steering;
            const physics::java1201::BoatControls rowing{keys.left, keys.right, keys.forward, keys.back,
                                                         vehicle.weightless};
            BorderSide side;
            physics::java1201::TickBoat(boat, next.motion, terrain->around(boat, side), rowing);

            if (!java::ValidPositionLook({{boat.x, boat.y, boat.z}, boat.yaw, vehicle.pitch})) {
                rowed.remove(actor);
                continue;
            }
            moves.put(actor, {.position = {boat.x, boat.y, boat.z},
                              .velocity = {boat.vx, boat.vy, boat.vz},
                              .yaw = boat.yaw,
                              .pitch = vehicle.pitch,
                              .onGround = boat.onGround,
                              .paddles = rowing.Paddles()});
            rowed.put(actor, next);
        }
    }
}
