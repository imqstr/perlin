#include "client/systems/player/system/FlightPermissionSystem.hpp"

namespace perlin::movement {
    void enforceFlightPermission(Query<Has<Spectator>, Without<Flying>> grounded,
                                 Query<Has<Flying, FlightForbidden>, Without<Spectator>> forbidden,
                                 Change<FlightRequest> requests) {
        for (const auto [actor] : grounded.each()) {
            requests.put(actor, FlightRequest::Start);
        }
        for (const auto [actor] : forbidden.each()) {
            requests.put(actor, FlightRequest::Stop);
        }
    }
}
