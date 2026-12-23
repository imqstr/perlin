#include "client/systems/player/system/FlightPermissionSystem.hpp"

#include "client/systems/player/component/FlightForbidden.hpp"
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Spectator.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    void enforceFlightPermission(entt::registry& actors) {
        for (const auto actor : actors.view<const Spectator>(entt::exclude<Flying>)) {
            actors.emplace_or_replace<FlightRequest>(actor, FlightRequest::Start);
        }
        for (const auto actor : actors.view<const Flying, const FlightForbidden>(entt::exclude<Spectator>)) {
            actors.emplace_or_replace<FlightRequest>(actor, FlightRequest::Stop);
        }
    }
}
