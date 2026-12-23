#include "client/systems/player/system/FlightActionSystem.hpp"

#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/SetFlag.hpp"

namespace perlin::movement {
    void applyFlightRequests(entt::registry& actors) {
        for (const auto [actor, request] : actors.view<const FlightRequest>().each()) {
            setFlag<Flying>(actors, actor, request == FlightRequest::Start);
        }
    }
}
