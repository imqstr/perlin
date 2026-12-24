#pragma once
#include "client/systems/player/component/bedrock/NearbyMobs.hpp"
#include "client/systems/player/component/bedrock/RiptideRequest.hpp"
#include "client/systems/player/component/bedrock/Simulated.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void startRiptide(Query<Read<physics::State>, ReadWrite<physics::Input>, Read<NearbyMobs>,
                            Maybe<RiptideRequest, Simulated>>
                          actors,
                      Change<RiptideRequest> requests);
}
