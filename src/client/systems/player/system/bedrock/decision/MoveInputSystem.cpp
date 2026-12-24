#include "client/systems/player/system/bedrock/decision/MoveInputSystem.hpp"

namespace perlin::movement {
    void scaleMoveInput(Query<Read<StickInput>, Read<SneakInput>, Read<SneakSpeed>,
                              ReadWrite<physics::MoveVector>, Maybe<Flying, Sneaking, Swimming, TouchesWater>>
                            actors) {
        for (const auto [actor, stick, sneak, speed, move] : actors.each()) {
            const bool slow =
                (sneak.held || actors.has<Sneaking>(actor)) && !actors.hasAny<Flying, Swimming>(actor);
            move = physics::ProcessMoveInput(stick.forward, stick.strafe, slow,
                                             actors.has<TouchesWater>(actor), 1.0f, speed.scale);
        }
    }
}
