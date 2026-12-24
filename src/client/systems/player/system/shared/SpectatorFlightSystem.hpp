#pragma once
#include "client/systems/player/component/shared/FlightRequest.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void startSpectatorFlight(Query<Has<Spectator>, Without<Flying>> grounded,
                              Change<FlightRequest> requests);
}
