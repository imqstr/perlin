#pragma once
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    // Moves the body until blocks stop it, and up a step where that gets further.
    void collideJava189(
        JavaWalkers<ReadWrite<physics::State>, ReadWrite<Stride>, ReadWrite<BorderSide>, Without<Spectator>>
            walkers,
        Shared<JavaTerrain> terrain);
    void collideJava1201(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Read<ArmorPerks>,
                                     ReadWrite<Stride>, ReadWrite<BorderSide>, Without<Spectator>>
                             walkers,
                         Shared<JavaTerrain> terrain);

    void liftJava189Spectator(JavaWalkers<ReadWrite<physics::State>, Has<Spectator>> spectators);
    void
    moveJava189Spectator(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Has<Spectator>> spectators);
    void
    moveJava1201Spectator(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Has<Spectator>> spectators);

    void countJavaFall(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Without<Spectator>> walkers);
    void stopAtJavaWalls(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>> walkers);
}
