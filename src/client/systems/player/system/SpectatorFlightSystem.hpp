#pragma once
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Spectator.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void startSpectatorFlight(Query<Has<Spectator>, Without<Flying>> grounded,
                              Change<FlightRequest> requests);
}
