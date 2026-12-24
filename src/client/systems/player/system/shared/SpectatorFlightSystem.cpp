#include "client/systems/player/system/shared/SpectatorFlightSystem.hpp"

namespace perlin::movement {
    void startSpectatorFlight(Query<Has<Spectator>, Without<Flying>> grounded,
                              Change<FlightRequest> requests) {
        for (const auto [actor] : grounded.each()) {
            requests.put(actor, FlightRequest::Start);
        }
    }
}
