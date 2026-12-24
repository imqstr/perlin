#include "client/systems/player/system/bedrock/interaction/UseIntentSystem.hpp"

namespace perlin::interaction {
    void requestUse(Query<Read<UseInput>, Read<UseTarget>, ReadWrite<UseClock>, Without<UsingItem>,
                          Maybe<PressAnswered, UseFinished, UseNeedsRelease, RepeatingUse>>
                        ready,
                    Change<PressAnswered> answered, Change<UseRequest> requests) {
        for (const auto [actor, input, target, clock] : ready.each()) {
            const bool aimsAtAir = target.use == blockuse::Use::Nothing;
            const bool due =
                input.held && target.buildDue.value_or(clock.sinceUse >= UseClock::kRepeatSeconds);
            const bool throws =
                input.held && aimsAtAir && ready.has<RepeatingUse>(actor) && clock.airUseReady();
            if (!input.pressed && !due && !throws) {
                continue;
            }
            clock.sinceUse = 0.0;
            if (ready.has<PressAnswered>(actor)) {
                continue;
            }
            const bool again = throws || (due && ready.has<UseFinished>(actor));
            const bool clicksAgain = target.use == blockuse::Use::Place ||
                                     target.use == blockuse::Use::Brush ||
                                     (target.use == blockuse::Use::Interact && target.buildDue);
            requests.put(actor, {.click = input.pressed || clicksAgain,
                                 .inAir = (input.pressed || again) && aimsAtAir && !target.insidePlayer &&
                                          clock.airUseReady() && !ready.has<UseNeedsRelease>(actor)});
        }
        answered.clear();
    }
}
