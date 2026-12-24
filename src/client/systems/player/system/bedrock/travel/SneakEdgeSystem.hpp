#pragma once
#include "client/systems/player/component/bedrock/MoveSweep.hpp"
#include "client/systems/player/component/bedrock/Tempted.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    // A sneaking player on the ground does not leave an edge, not even by flying.
    void stopAtEdge(Query<ReadWrite<physics::State>, ReadWrite<MoveSweep>, Read<physics::Attributes>,
                          Read<SneakInput>, Maybe<Tempted>>
                        actors);
}
