#pragma once
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void levitate(Query<ReadWrite<physics::State>, Read<StatusEffects>, Has<Travelling>,
                        Without<FlightTravel, HeldByTeleport>>
                      actors);
}
