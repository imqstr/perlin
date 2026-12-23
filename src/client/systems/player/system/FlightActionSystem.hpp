#pragma once
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applyFlightRequests(Query<Read<FlightRequest>> requests, Change<Flying> flying);
}
