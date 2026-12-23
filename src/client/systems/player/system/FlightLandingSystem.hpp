#pragma once
#include "client/systems/player/component/Flying.hpp"
#include "client/systems/player/component/Landed.hpp"
#include "client/systems/player/component/Spectator.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void landFlight(Query<Read<physics::State>, Has<Flying>, Without<Spectator>> flyers,
                    Change<Flying> flying, Change<Landed> landed);
}
