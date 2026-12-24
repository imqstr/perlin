#pragma once
#include "client/systems/player/component/bedrock/FlightForbidden.hpp"
#include "client/systems/player/component/shared/FlightRequest.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void stopForbiddenFlight(Query<Has<Flying, FlightForbidden>, Without<Spectator>> flyers,
                             Change<FlightRequest> requests);
}
