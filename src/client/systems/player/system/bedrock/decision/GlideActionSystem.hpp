#pragma once
#include "client/systems/player/component/shared/GlideRequest.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applyGlideRequests(Query<Read<GlideRequest>> requests, Change<Gliding> gliding);
}
