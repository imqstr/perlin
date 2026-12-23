#pragma once
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/Tempted.hpp"
#include "client/systems/player/component/bedrock/TravelType.hpp"
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // A sneaking player does not walk off an edge.
    void stopAtEdge(Query<ReadWrite<physics::State>, ReadWrite<MoveSweep>, Read<physics::Attributes>,
                          Read<SneakInput>, Without<FlightTravel, Flying>, Maybe<Tempted>>
                        actors);
}
