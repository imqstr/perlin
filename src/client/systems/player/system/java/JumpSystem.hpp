#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/java/FluidDepth.hpp"
#include "client/systems/player/component/java/JumpBoost.hpp"
#include "client/systems/player/component/java/JumpCooldown.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"

namespace perlin::movement {
    void coolJava189Jump(JavaWalkers<ReadWrite<JumpCooldown>, Read<JumpInput>> waiting,
                         Change<JumpCooldown> cooldowns);
    // The key rises in a fluid and jumps on the ground, also in flight.
    void jumpJava189(
        JavaWalkers<ReadWrite<physics::State>, Read<JumpInput>, Maybe<JumpBoost, JumpCooldown, Sprinting>>
            jumpers,
        Change<JumpCooldown> cooldowns);

    // Only waits while the player could jump.
    void coolJava1201Jump(
        JavaWalkers<ReadWrite<JumpCooldown>, Read<physics::State>, Read<FluidDepth>, Read<JumpInput>,
                    Without<Flying, Gliding>, Maybe<TravelsInLava, TravelsInWater>>
            waiting,
        Change<JumpCooldown> cooldowns);
    // The key rises where the fluid is deep and jumps from the ground of a shallow one.
    void
    jumpInJava1201Fluid(JavaWalkers<ReadWrite<physics::State>, Read<FluidDepth>, Read<JumpInput>,
                                    Maybe<JumpBoost, JumpCooldown, Sprinting, TravelsInLava, TravelsInWater>>
                            swimmers,
                        Shared<JavaTerrain> terrain, Change<JumpCooldown> cooldowns);
    void jumpJava1201(JavaWalkers<ReadWrite<physics::State>, Read<JumpInput>,
                                  Without<Flying, Gliding, TravelsInLava, TravelsInWater>,
                                  Maybe<JumpBoost, JumpCooldown, Sprinting>>
                          jumpers,
                      Shared<JavaTerrain> terrain, Change<JumpCooldown> cooldowns);
}
