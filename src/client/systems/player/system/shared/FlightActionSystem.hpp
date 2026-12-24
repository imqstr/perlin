#pragma once
#include "client/systems/player/component/shared/FlightRequest.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applyFlightRequests(Query<Read<FlightRequest>> requests, Change<Flying> flying);
}
