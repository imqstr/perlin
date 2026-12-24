#pragma once
#include "client/systems/player/component/bedrock/SprintRequest.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applySprintRequests(Query<Read<SprintRequest>> requests, Change<Sprinting> sprinting);
}
