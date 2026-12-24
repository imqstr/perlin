#include "client/systems/player/system/bedrock/travel/StepUpSystem.hpp"

namespace perlin::movement {
    void stepUp(Query<Read<physics::State>, ReadWrite<MoveSweep>, Read<physics::Attributes>,
                      Maybe<StepsUpOnce, WasFlying>>
                    actors,
                Change<StepsUpOnce> once) {
        namespace bds = physics::bds;
        for (const auto [actor, state, sweep, attributes] : actors.each()) {
            bool forced = actors.has<StepsUpOnce>(actor);
            if (bds::ShouldAutoStep(attributes.maxAutoStep, sweep.requested, sweep.resolved.displacement,
                                    state.onGround, actors.has<WasFlying>(actor), forced)) {
                bds::TryAutoStep(sweep.start, sweep.requested, attributes.maxAutoStep, sweep.obstacles.boxes,
                                 sweep.recoveryLimits, sweep.resolved);
            }
            once.remove(actor);
        }
    }
}
