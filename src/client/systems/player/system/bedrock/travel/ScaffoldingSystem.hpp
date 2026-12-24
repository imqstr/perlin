#pragma once
#include "client/systems/player/component/bedrock/ClimbAbility.hpp"
#include "client/systems/player/component/bedrock/ScaffoldingContact.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Sneaking.hpp"
#include "client/systems/player/component/shared/Terrain.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void senseScaffolding(
        Query<Read<physics::State>, Read<SneakInput>, Read<ClimbAbility>, Maybe<Sneaking>> actors,
        Shared<Terrain> terrain, Change<ScaffoldingContact> contacts);
    void descendScaffolding(
        Query<ReadWrite<physics::State>, Read<ScaffoldingContact>, Has<Travelling>, Without<WasFlying>>
            actors);
    void breakFallOnScaffolding(
        Query<ReadWrite<physics::State>, Read<ClimbAbility>, Has<Travelling>, Maybe<SneakInput>> actors,
        Shared<Terrain> terrain);
}
