#pragma once
#include "client/systems/player/component/Crawling.hpp"
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/ForcedSneak.hpp"
#include "client/systems/player/component/Gliding.hpp"
#include "client/systems/player/component/HeadInWater.hpp"
#include "client/systems/player/component/JumpInput.hpp"
#include "client/systems/player/component/Look.hpp"
#include "client/systems/player/component/LookHeight.hpp"
#include "client/systems/player/component/SneakInput.hpp"
#include "client/systems/player/component/Spectator.hpp"
#include "client/systems/player/component/Sprinting.hpp"
#include "client/systems/player/component/Swimming.hpp"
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
