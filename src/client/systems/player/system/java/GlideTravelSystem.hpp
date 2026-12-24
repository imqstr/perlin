#pragma once
#include "client/systems/player/component/shared/Gliding.hpp"
#include "client/systems/player/component/java/AttachedRockets.hpp"
#include "client/systems/player/component/java/LookPitch.hpp"
#include "client/systems/player/component/java/TravelsInLava.hpp"
#include "client/systems/player/component/java/TravelsInWater.hpp"
#include "client/systems/player/component/java/Weight.hpp"
#include "client/systems/player/system/java/Walkers.hpp"
#include "world/movement/PlayerPhysics.hpp"

namespace perlin::movement {
    void steerJava1122Glide(JavaWalkers<ReadWrite<physics::State>, Read<Gliding>, Read<LookPitch>,
                                        Without<TravelsInLava, TravelsInWater>>
                                gliders);

    void stopJava1201Glide(
        JavaWalkers<Read<physics::State>, Read<Gliding>, Maybe<TravelsInLava, TravelsInWater>> gliders,
        Change<Gliding> gliding);
    void steerJava1201Glide(
        JavaWalkers<ReadWrite<physics::State>, Read<Gliding>, Read<LookPitch>, Read<Weight>> gliders);
    void landJava1201Glide(JavaWalkers<Read<physics::State>, Read<Gliding>> gliders, Change<Gliding> gliding);

    void boostJavaGliders(
        JavaWalkers<ReadWrite<physics::State>, Read<Gliding>, Read<LookPitch>, Read<AttachedRockets>>
            gliders);
}
