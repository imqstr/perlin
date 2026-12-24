#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Spectator.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    // Stops a fall. Slime and beds throw the player back up.
    void landJava189(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Spectator>> walkers,
                     Shared<JavaTerrain> terrain);
    void landJava1201(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Spectator>,
                                  Maybe<Flying, Gliding, TravelsInWater>>
                          walkers,
                      Shared<JavaTerrain> terrain);

    void slowOnJava189Slime(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Flying>> walkers,
                            Shared<JavaTerrain> terrain);
    void slowOnJava1201Slime(JavaWalkers<ReadWrite<physics::State>, Read<SneakInput>, Without<Spectator>,
                                         Maybe<Flying, Gliding, TravelsInWater>>
                                 walkers,
                             Shared<JavaTerrain> terrain);
}
