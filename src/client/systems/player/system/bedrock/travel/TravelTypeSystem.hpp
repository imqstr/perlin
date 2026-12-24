#pragma once
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/WasFlying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void chooseTravelType(
        Query<Read<physics::State>, Has<Travelling>, Without<HeldByTeleport>, Maybe<Gliding, WasFlying>>
            actors,
        Change<WaterTravel> water, Change<LavaTravel> lava, Change<GlideTravel> glide,
        Change<FlightTravel> flight, Change<WalkTravel> walk);
}
