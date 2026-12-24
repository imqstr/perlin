#pragma once
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/bedrock/HeadInWater.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/bedrock/Look.hpp"
#include "client/systems/player/component/bedrock/LookHeight.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void prepareTravel(
        Query<ReadWrite<physics::Input>, Read<physics::MoveVector>, Read<Look>, Read<LookHeight>,
              Read<JumpInput>, Read<SneakInput>,
              Maybe<Crawling, Flying, ForcedSneak, Gliding, HeadInWater, Spectator, Sprinting, Swimming>>
            actors);
}
