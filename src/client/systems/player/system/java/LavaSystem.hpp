#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/java/FluidDepth.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void senseJava189Lava(JavaWalkers<ReadWrite<physics::State>, Maybe<Flying, TravelsInWater>> walkers,
                          Shared<JavaTerrain> terrain, Change<TravelsInLava> travels);
    void senseJava1201Lava(
        JavaWalkers<ReadWrite<physics::State>, ReadWrite<FluidDepth>, Maybe<Flying, TravelsInWater>> walkers,
        Shared<JavaTerrain> terrain, Change<TravelsInLava> travels);
}
