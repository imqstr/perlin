#include "client/systems/player/system/JavaControlsSystem.hpp"

namespace perlin::movement {
    void settleControls(
        Query<ReadWrite<physics::java189::Controls>, Read<java::MovementAttribute>, Maybe<Flying, Sprinting>>
            actors) {
        for (const auto [actor, controls, speed] : actors.each()) {
            controls.speed = speed.Speed();
            controls.sprint = actors.has<Sprinting>(actor);
            controls.flying = actors.has<Flying>(actor);
        }
    }
}
