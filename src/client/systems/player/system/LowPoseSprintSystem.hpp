#pragma once
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/SprintInput.hpp"
#include "client/systems/player/component/SprintRequest.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void refuseLowSprint(Query<Read<SprintInput>, Maybe<Crawling, Sprinting, SwimBlocked>> actors,
                         Change<SprintRequest> requests);
}
