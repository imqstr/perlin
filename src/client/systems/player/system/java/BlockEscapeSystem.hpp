#pragma once
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    // Pushes a player who stands inside a block to its nearest open side.
    void escapeJava189Blocks(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>> walkers,
                             Shared<JavaTerrain> terrain);
    void escapeJava1201Blocks(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Read<ArmorPerks>,
                                          ReadWrite<BorderSide>, Without<Spectator>>
                                  walkers,
                              Shared<JavaTerrain> terrain);
}
