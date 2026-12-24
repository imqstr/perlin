#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/java/FlightClimb.hpp"
#include "client/systems/player/component/java/FluidDepth.hpp"
#include "client/systems/player/component/java/Stride.hpp"
#include "client/systems/player/component/java/TravelDrag.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/component/java/Weight.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/system/java/Walkers.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    // What is left of the speed for the next tick.
    void slowJavaWalk(JavaWalkers<ReadWrite<physics::State>, Read<TravelDrag>,
                                  Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                          walkers);
    void slowJavaFlight(
        JavaWalkers<ReadWrite<physics::State>, Read<TravelDrag>, Read<FlightClimb>, Has<Flying>> flyers);

    void slowInJava189Water(
        JavaWalkers<ReadWrite<physics::State>, Read<TravelDrag>, Has<TravelsInWater>> swimmers);
    void slowInJava189Lava(JavaWalkers<ReadWrite<physics::State>, Has<TravelsInLava>> swimmers);

    void slowInJava1201Water(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Read<TravelDrag>,
                                         Read<Weight>, Has<TravelsInWater>, Maybe<Sprinting>>
                                 swimmers);
    void slowInJava1201Lava(JavaWalkers<ReadWrite<physics::State>, Read<Stride>, Read<FluidDepth>,
                                        Read<Weight>, Has<TravelsInLava>, Maybe<Sprinting>>
                                swimmers);
}
