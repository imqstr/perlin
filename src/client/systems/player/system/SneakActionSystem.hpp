#pragma once
#include "client/systems/player/component/SneakRequest.hpp"
#include "client/systems/player/component/Sneaking.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applySneakRequests(Query<Read<SneakRequest>> requests, Change<Sneaking> sneaking);
}
