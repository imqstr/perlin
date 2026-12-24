#pragma once
#include "client/systems/player/component/bedrock/SwimRequest.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applySwimRequests(Query<Read<SwimRequest>> requests, Change<Swimming> swimming);
}
