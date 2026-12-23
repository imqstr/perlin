#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/StuckInBlock.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void dropJava189Drift(JavaWalkers<ReadWrite<physics::State>> walkers);
    void dropJava1122Drift(JavaWalkers<ReadWrite<physics::State>> walkers);

    void beginJavaStride(JavaWalkers<Read<physics::State>, ReadWrite<Stride>> walkers);
    void pullOutOfJavaBlock(
        JavaWalkers<ReadWrite<physics::State>, ReadWrite<Stride>, Read<JavaStuckInBlock>, Without<Spectator>>
            walkers,
        Change<JavaStuckInBlock> stuck);

    // Shortens the stride of a player who sneaks at an edge. The versions look down differently far.
    using JavaEdgeWalkers = JavaWalkers<Read<physics::State>, Read<SneakInput>, ReadWrite<Stride>,
                                        ReadWrite<BorderSide>, Without<Spectator>>;
    void stopAtJava189Edge(JavaEdgeWalkers walkers, Shared<JavaTerrain> terrain);
    void stopAtJava1122Edge(JavaEdgeWalkers walkers, Shared<JavaTerrain> terrain);
    void stopAtJava1201Edge(
        JavaWalkers<Read<physics::State>, Read<SneakInput>, Read<ArmorPerks>, ReadWrite<Stride>,
                    ReadWrite<BorderSide>, Without<Flying, Gliding, TravelsInWater>>
            walkers,
        Shared<JavaTerrain> terrain);
}
