#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void senseJavaLadder(JavaWalkers<ReadWrite<physics::State>, Maybe<Spectator>> walkers,
                         Shared<JavaTerrain> terrain);

    // A ladder limits the speed and holds a player who sneaks.
    void clingToJava189Ladder(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>,
                                          Without<Gliding, TravelsInLava, TravelsInWater>>
                                  climbers);
    void clingToJava1201Ladder(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>,
                                           Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                                   climbers,
                               Shared<JavaTerrain> terrain);

    // Moving against a ladder climbs it.
    void climbJava189Ladder(
        JavaWalkers<ReadWrite<physics::State>, Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
            climbers,
        Shared<JavaTerrain> terrain);
    void climbJava1201Ladder(JavaWalkers<ReadWrite<physics::State>, Read<JumpInput>, Read<ArmorPerks>,
                                         Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                                 climbers,
                             Shared<JavaTerrain> terrain);
}
