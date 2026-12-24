#include "client/systems/player/system/shared/FlightActionSystem.hpp"

namespace perlin::movement {
    void applyFlightRequests(Query<Read<FlightRequest>> requests, Change<Flying> flying) {
        for (const auto [actor, request] : requests.each()) {
            flying.set(actor, request == FlightRequest::Start);
        }
    }
}
