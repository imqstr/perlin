#pragma once
#include "client/systems/player/component/GlideRequest.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applyGlideRequests(Query<Read<GlideRequest>> requests, Change<Gliding> gliding);
}
