#pragma once
#include "client/systems/player/component/bedrock/LastRotation.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/LookHeight.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void measureLookHeight(Query<Read<LastRotation>, Read<Look>, ReadWrite<LookHeight>> actors);
}
