#pragma once
#include "client/systems/player/component/shared/FlightTap.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void ageFlightTaps(Query<ReadWrite<FlightTap>> tapping, Change<FlightTap> taps);
}
