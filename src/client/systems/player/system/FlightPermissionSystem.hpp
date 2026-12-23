#pragma once
#include "client/systems/player/component/FlightForbidden.hpp"
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Spectator.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void enforceFlightPermission(Query<Has<Spectator>, Without<Flying>> grounded,
                                 Query<Has<Flying, FlightForbidden>, Without<Spectator>> forbidden,
                                 Change<FlightRequest> requests);
}
