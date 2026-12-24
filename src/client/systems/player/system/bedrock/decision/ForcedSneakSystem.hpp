#pragma once
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/Headroom.hpp"
#include "client/systems/player/component/bedrock/SwimBlocked.hpp"
#include "client/systems/player/component/bedrock/Upright.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void forceSneaking(Query<Read<Headroom>, Maybe<SwimBlocked, Upright>> actors,
                       Change<ForcedSneak> forcedSneak);
}
