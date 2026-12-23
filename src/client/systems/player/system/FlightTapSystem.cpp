#include "client/systems/player/system/FlightTapSystem.hpp"

#include "client/systems/player/component/FlightTap.hpp"

#include <entt/entity/registry.hpp>

namespace perlin::movement {
    void ageFlightTaps(entt::registry& actors) {
        for (const auto [actor, tap] : actors.view<FlightTap>().each()) {
            if (--tap.ticks == 0) {
                actors.erase<FlightTap>(actor);
            }
        }
    }
}
