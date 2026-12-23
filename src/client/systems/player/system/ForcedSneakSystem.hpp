#pragma once
#include "client/systems/player/component/ForcedSneak.hpp"
#include "client/systems/player/component/Headroom.hpp"
#include "client/systems/player/component/SwimBlocked.hpp"
#include "client/systems/player/component/Upright.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void forceSneaking(Query<Read<Headroom>, Maybe<SwimBlocked, Upright>> actors,
                       Change<ForcedSneak> forcedSneak);
}
