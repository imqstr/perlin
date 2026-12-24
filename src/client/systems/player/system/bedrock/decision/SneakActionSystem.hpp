#pragma once
#include "client/systems/player/component/bedrock/SneakRequest.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applySneakRequests(Query<Read<SneakRequest>> requests, Change<Sneaking> sneaking);
}
