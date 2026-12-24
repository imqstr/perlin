#pragma once
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/InsideBlocks.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseInsideBlocks(
        Query<Read<physics::State>, Has<Travelling>, Maybe<Flying, ForcedSneak, SneakInput>> actors,
        Shared<Terrain> terrain, Change<InsideBlocks> insides);
}
