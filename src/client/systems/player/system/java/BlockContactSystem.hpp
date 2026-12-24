#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/StuckInBlock.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    // The blocks that the body overlaps act on it one after the other: webs and soul sand, later also
    // bushes, powder snow, honey and bubble columns.
    void touchJava189Blocks(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>, Maybe<Flying>> walkers,
                            Shared<JavaTerrain> terrain, Change<JavaStuckInBlock> stuck);
    void touchJava1201Blocks(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>> walkers,
                             Shared<JavaTerrain> terrain, Change<JavaStuckInBlock> stuck);
    // Soul sand and honey slow every step on them.
    void
    slowOnJava1201Block(JavaWalkers<ReadWrite<physics::State>, Read<ArmorPerks>, Without<Spectator>> walkers,
                        Shared<JavaTerrain> terrain);
}
