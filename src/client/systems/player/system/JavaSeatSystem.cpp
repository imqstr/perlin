#include "client/systems/player/system/JavaSeatSystem.hpp"

namespace perlin::movement {
    namespace {
        void sit(physics::State& state, double x, double y, double z) {
            state.x = x;
            state.y = y;
            state.z = z;
            state.vx = state.vy = state.vz = 0;
            state.gliding = state.swimming = state.crawling = false;
            state.hasBox = false;
        }
    }

    void
    takeSeats(Query<ReadWrite<physics::State>, Read<Passenger>, Without<BoatPassenger, Immobile>> riders) {
        for (const auto [actor, state, passenger] : riders.each()) {
            sit(state, passenger.seat.x, passenger.seat.y, passenger.seat.z);
        }
    }

    void sitInJava1122Boats(Query<ReadWrite<physics::State>, Read<JavaVehicle>, Has<BoatPassenger>,
                                  Without<Immobile>, Maybe<VehicleMove>>
                                riders) {
        for (const auto [actor, state, vehicle] : riders.each()) {
            const auto* move = riders.find<VehicleMove>(actor);
            const auto& position = move ? move->position : vehicle.position;
            physics::java1122::BoatState boat{.x = position.x, .y = position.y, .z = position.z};
            boat.yaw = move ? move->yaw : vehicle.yaw;
            const auto seat = physics::java1122::BoatSeat(boat, vehicle.passenger, vehicle.passengers);
            sit(state, seat[0], seat[1], seat[2]);
        }
    }

    void sitInJava1201Boats(Query<ReadWrite<physics::State>, Read<JavaVehicle>, Has<BoatPassenger>,
                                  Without<Immobile>, Maybe<RowedBoat1201, VehicleMove>>
                                riders) {
        for (const auto [actor, state, vehicle] : riders.each()) {
            const auto* move = riders.find<VehicleMove>(actor);
            const auto* rowed = riders.find<RowedBoat1201>(actor);
            const auto& position = move ? move->position : vehicle.position;
            const float yaw = move ? move->yaw : vehicle.yaw;
            state.yaw = physics::java1201::BoatRiderYaw(state.yaw + (rowed ? rowed->motion.turn : 0.0f), yaw);
            const auto seat =
                physics::java1201::BoatSeat(yaw, vehicle.kind == JavaVehicle::Kind::ChestBoat, vehicle.bamboo,
                                            vehicle.passengers > 1, vehicle.passenger == 0);
            sit(state, position.x + seat[0], position.y + seat[1], position.z + seat[2]);
        }
    }
}
