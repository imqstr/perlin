#pragma once
#include "client/systems/player/EyeLevel.hpp"
#include "client/systems/player/component/bedrock/ForcedSneak.hpp"
#include "client/systems/player/component/bedrock/GivenSize.hpp"
#include "client/systems/player/component/bedrock/SwimAmount.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Crawling.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void takePose(Query<ReadWrite<physics::State>, Has<Travelling>,
                        Maybe<Crawling, Flying, ForcedSneak, GivenSize, Gliding, SneakInput, Swimming>>
                      actors);
    void lowerEyes(Query<Read<physics::State>, ReadWrite<EyeLevel>, Has<Travelling>,
                         Maybe<Flying, ForcedSneak, SneakInput>>
                       actors);
    void lieDownToSwim(
        Query<Read<physics::State>, ReadWrite<SwimAmount>, Has<Travelling>, Maybe<Gliding, Swimming>> actors);
}
