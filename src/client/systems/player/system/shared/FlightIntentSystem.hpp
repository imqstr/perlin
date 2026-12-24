#pragma once
#include "client/systems/player/component/shared/FlightRequest.hpp"
#include "client/systems/player/component/shared/FlightTap.hpp"
#include "client/systems/player/component/shared/FlightToggleEnabled.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void requestFlight(Query<Read<JumpInput>, Has<FlightToggleEnabled>, Maybe<FlightTap, Flying>> jumpers,
                       Change<FlightTap> taps, Change<FlightRequest> requests);
}
