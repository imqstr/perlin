#pragma once
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    // A swimmer who meets a wall hops out where there is room above the shore.
    void leaveJava189Fluid(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, ReadWrite<BorderSide>,
                                       Maybe<TravelsInLava, TravelsInWater>>
                               swimmers,
                           Shared<JavaTerrain> terrain);
    void leaveJava1201Fluid(
        JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Read<SneakInput>, Read<ArmorPerks>,
                    ReadWrite<BorderSide>, Maybe<TravelsInLava, TravelsInWater>>
            swimmers,
        Shared<JavaTerrain> terrain);
}
