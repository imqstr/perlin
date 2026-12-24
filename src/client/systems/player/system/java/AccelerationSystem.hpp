#pragma once
#include "client/systems/player/component/shared/Flying.hpp"
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/shared/JumpInput.hpp"
#include "client/systems/player/component/shared/SneakInput.hpp"
#include "client/systems/player/component/shared/Sprinting.hpp"
#include "client/systems/player/component/shared/Swimming.hpp"
#include "client/systems/player/component/java/AirSpeed.hpp"
#include "client/systems/player/component/java/ArmorPerks.hpp"
#include "client/systems/player/component/java/DolphinsGrace.hpp"
#include "client/systems/player/component/java/FlightClimb.hpp"
#include "client/systems/player/component/java/FlySpeed.hpp"
#include "client/systems/player/component/java/Heading.hpp"
#include "client/systems/player/component/java/LookPitch.hpp"
#include "client/systems/player/component/java/Terrain.hpp"
#include "client/systems/player/component/java/TravelDrag.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/system/java/Walkers.hpp"
#include "network/java/JavaMovement.hpp"

namespace perlin::movement {
    // The vertical keys of a flight count before the small speeds are dropped.
    void climbInJava189Flight(
        JavaWalkers<ReadWrite<physics::State>, Read<FlySpeed>, Read<JumpInput>, Read<SneakInput>, Has<Flying>>
            flyers);
    void
    accelerateJava189Flight(JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                                        Read<FlySpeed>, Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                                        ReadWrite<FlightClimb>, Has<Flying>, Maybe<Sprinting>>
                                flyers,
                            Shared<JavaTerrain> terrain);
    void accelerateJava189Swim(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Read<ArmorPerks>,
                    Read<java::MovementAttribute>, ReadWrite<TravelDrag>, Has<TravelsInWater>>
            swimmers);
    void
    accelerateJava189Walk(JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                                      Read<AirSpeed>, Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                                      Without<Flying, Gliding, TravelsInLava, TravelsInWater>>
                              walkers,
                          Shared<JavaTerrain> terrain);
    void updateJava189AirSpeed(JavaWalkers<ReadWrite<AirSpeed>, Maybe<Sprinting>> walkers);

    void accelerateJava1201Flight(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Read<FlySpeed>,
                    Read<JumpInput>, Read<SneakInput>, ReadWrite<TravelDrag>, ReadWrite<FlightClimb>,
                    Has<Flying>, Maybe<Sprinting>>
            flyers);
    // A swimmer turns towards the view, except upwards at the surface.
    void steerJava1201Swim(JavaWalkers<ReadWrite<physics::State>, Read<LookPitch>, Read<JumpInput>,
                                       Has<Swimming, TravelsInWater>>
                               swimmers,
                           Shared<JavaTerrain> terrain);
    void
    accelerateJava1201Swim(JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                                       Read<ArmorPerks>, Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                                       Has<TravelsInWater>, Maybe<DolphinsGrace, Sprinting>>
                               swimmers);
    void accelerateJava1201Walk(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>,
                    Read<java::MovementAttribute>, ReadWrite<TravelDrag>,
                    Without<Flying, Gliding, TravelsInLava, TravelsInWater>, Maybe<Sprinting>>
            walkers,
        Shared<JavaTerrain> terrain);

    void accelerateJava189InLava(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Has<TravelsInLava>>
            swimmers);
    void accelerateJava1201InLava(
        JavaWalkers<ReadWrite<physics::State>, Read<physics::MoveVector>, Read<Heading>, Has<TravelsInLava>>
            swimmers);
}
