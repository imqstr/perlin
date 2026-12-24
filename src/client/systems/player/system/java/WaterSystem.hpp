#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/FlewAtTickStart.hpp"
#include "client/systems/player/component/java/FluidDepth.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void rememberJavaFlight(Query<Has<Flying>> flyers, Change<FlewAtTickStart> flew);

    void senseJava189Water(JavaWalkers<ReadWrite<physics::State>, Maybe<FlewAtTickStart, Flying>> walkers,
                           Shared<JavaTerrain> terrain, Change<TravelsInWater> travels);
    // A dry player who moves into water is pushed in the same tick.
    void enterJava189Water(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>, Maybe<Flying>> walkers,
                           Shared<JavaTerrain> terrain);

    void
    senseJava1201Water(JavaWalkers<ReadWrite<physics::State>, ReadWrite<FluidDepth>, Maybe<Flying>> walkers,
                       Shared<JavaTerrain> terrain, Change<TravelsInWater> travels);
    void sinkInJava1201Water(
        JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Has<TravelsInWater>> swimmers);
}
