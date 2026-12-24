#include "client/systems/player/system/bedrock/travel/PassengerSystem.hpp"

namespace perlin::movement {
    void seatPassengers(Query<ReadWrite<physics::State>, Read<Passenger>> passengers, Change<Flying> flying) {
        for (const auto [actor, state, passenger] : passengers.each()) {
            state.x = passenger.seat.x;
            state.y = passenger.seat.y;
            state.z = passenger.seat.z;
            state.vx = state.vy = state.vz = 0;
            state.onGround = true;
            flying.remove(actor);
        }
    }
}
