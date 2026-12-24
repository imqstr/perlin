#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/java/Levitation.hpp"
#include "client/systems/player/component/java/SlowFalling.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/component/java/Weight.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void weighJava1201(JavaWalkers<ReadWrite<physics::State>, ReadWrite<Weight>, Maybe<SlowFalling>> walkers);

    void levitateJava(JavaWalkers<ReadWrite<physics::State>, Read<Levitation>,
                                  Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                          walkers);

    // Where the chunk is missing, a player sinks slowly to the bottom of the world.
    void fallJava189(
        JavaWalkers<ReadWrite<physics::State>, Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
            walkers,
        Shared<JavaTerrain> terrain);
    void fallJava1122(JavaWalkers<ReadWrite<physics::State>,
                                  Without<Flying, Gliding, Levitation, TravelsInLava, TravelsInWater>>
                          walkers,
                      Shared<JavaTerrain> terrain);
    void fallJava1201(JavaWalkers<ReadWrite<physics::State>, Read<Weight>,
                                  Without<Flying, Gliding, Levitation, TravelsInLava, TravelsInWater>>
                          walkers,
                      Shared<JavaTerrain> terrain);
}
