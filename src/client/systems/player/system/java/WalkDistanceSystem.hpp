#pragma once
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/WalkDistance.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void measureJava1122Walk(
        JavaWalkers<Read<physics::State>, Read<Stride>, Read<SneakInput>, ReadWrite<WalkDistance>> walkers);
    void measureJava1201Walk(JavaWalkers<Read<Stride>, ReadWrite<WalkDistance>, Maybe<Spectator>> walkers);
}
