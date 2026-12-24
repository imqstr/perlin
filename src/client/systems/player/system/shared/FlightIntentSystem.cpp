#include "client/systems/player/system/shared/FlightIntentSystem.hpp"

namespace perlin::movement {
    void requestFlight(Query<Read<JumpInput>, Has<FlightToggleEnabled>, Maybe<FlightTap, Flying>> jumpers,
                       Change<FlightTap> taps, Change<FlightRequest> requests) {
        for (const auto [actor, jump] : jumpers.each()) {
            if (!jump.pressed) {
                continue;
            }
            if (!jumpers.has<FlightTap>(actor)) {
                taps.put(actor);
                continue;
            }
            taps.remove(actor);
            requests.put(actor, jumpers.has<Flying>(actor) ? FlightRequest::Stop : FlightRequest::Start);
        }
    }
}
