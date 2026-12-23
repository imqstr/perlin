#pragma once
#include "client/systems/player/component/SwimRequest.hpp"
#include "client/systems/player/component/Swimming.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applySwimRequests(Query<Read<SwimRequest>> requests, Change<Swimming> swimming);
}
