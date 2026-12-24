#include "client/systems/player/system/bedrock/travel/JumpGaitSystem.hpp"

namespace perlin::movement {
    void updateJumpGait(Query<Read<physics::State>, Read<PreviousState>,
                              Maybe<Flying, Gliding, JumpStarted, Passenger, Teleported>>
                            actors,
                        Change<JumpGait> gaits, Change<JumpStarted> jumps) {
        for (const auto [actor, state, previous] : actors.each()) {
            const bool flying = actors.has<Flying>(actor);
            if (flying) {
                jumps.remove(actor);
            }
            if (actors.has<JumpStarted>(actor)) {
                gaits.set(actor, true);
            } else if (flying || previous.state.onGround || state.onGround || state.inWater || state.inLava ||
                       state.onClimbable || actors.hasAny<Gliding, Passenger, Teleported>(actor)) {
                gaits.remove(actor);
            }
        }
    }
}
