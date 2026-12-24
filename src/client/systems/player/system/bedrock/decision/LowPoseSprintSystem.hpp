#pragma once
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/SprintInput.hpp"
#include "client/systems/player/component/bedrock/SprintRequest.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void refuseLowSprint(Query<Read<SprintInput>, Maybe<Crawling, Sprinting, SwimBlocked>> actors,
                         Change<SprintRequest> requests);
}
