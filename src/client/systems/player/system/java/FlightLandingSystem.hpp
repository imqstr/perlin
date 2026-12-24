#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/Landed.hpp"
#include "util/Ecs.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    using namespace ecs;

    void landFlight(Query<Read<physics::State>, Has<Flying>, Without<Spectator>> flyers,
                    Change<Flying> flying, Change<Landed> landed);
}
