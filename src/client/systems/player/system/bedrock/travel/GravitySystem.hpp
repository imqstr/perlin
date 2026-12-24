#pragma once
#include "client/systems/player/component/bedrock/BounceGravity.hpp"
#include "client/systems/player/component/bedrock/ClimbsWall.hpp"
#include "client/systems/player/component/bedrock/HeldByTeleport.hpp"
#include "client/systems/player/component/bedrock/MovementScale.hpp"
#include "client/systems/player/component/bedrock/ScaffoldingContact.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/bedrock/Weightless.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/StatusEffects.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void applyGravity(Query<ReadWrite<physics::State>, Has<Travelling>,
                            Without<ClimbsWall, FlightTravel, GlideTravel, HeldByTeleport>,
                            Maybe<BounceGravity, Gliding, LavaTravel, MovementScale, ScaffoldingContact,
                                  StatusEffects, Swimming, WaterTravel, Weightless>>
                          actors);
}
