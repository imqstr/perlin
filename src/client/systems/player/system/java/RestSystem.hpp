#pragma once
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/java/Asleep.hpp"
#include "client/systems/player/component/shared/Immobile.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "util/Ecs.hpp"

namespace perlin::movement {
    using namespace ecs;

    void keepStill(Query<ReadWrite<physics::State>, Has<Immobile>> actors, Change<Sprinting> sprinting);
    void lieDownJava1122(Query<ReadWrite<physics::State>, Has<Asleep>> sleepers, Shared<JavaTerrain> terrain);
}
