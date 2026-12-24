#include "client/systems/player/system/bedrock/decision/ForbiddenFlightSystem.hpp"

namespace perlin::movement {
    void stopForbiddenFlight(Query<Has<Flying, FlightForbidden>, Without<Spectator>> flyers,
                             Change<FlightRequest> requests) {
        for (const auto [actor] : flyers.each()) {
            requests.put(actor, FlightRequest::Stop);
        }
    }
}
