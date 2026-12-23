#include "client/systems/player/system/FlightIntentSystem.hpp"

#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/FlightTap.hpp"
#include "client/systems/player/component/FlightToggleEnabled.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/JumpInput.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    void requestFlight(entt::registry& actors) {
        for (const auto [actor, jump] : actors.view<const JumpInput, const FlightToggleEnabled>().each()) {
            if (!jump.pressed) {
                continue;
            }
            if (!actors.all_of<FlightTap>(actor)) {
                actors.emplace<FlightTap>(actor);
                continue;
            }
            actors.erase<FlightTap>(actor);
            actors.emplace_or_replace<FlightRequest>(
                actor, actors.all_of<Flying>(actor) ? FlightRequest::Stop : FlightRequest::Start);
        }
    }
}
