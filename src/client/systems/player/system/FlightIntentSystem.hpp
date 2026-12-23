#pragma once
#include "client/systems/player/component/FlightRequest.hpp"
#include "client/systems/player/component/FlightTap.hpp"
#include "client/systems/player/component/FlightToggleEnabled.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestFlight(Query<Read<JumpInput>, Has<FlightToggleEnabled>, Maybe<FlightTap, Flying>> jumpers,
                       Change<FlightTap> taps, Change<FlightRequest> requests);
}
