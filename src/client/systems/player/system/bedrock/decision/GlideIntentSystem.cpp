#include "client/systems/player/system/bedrock/decision/GlideIntentSystem.hpp"

namespace perlin::movement {
    void requestGliding(Query<Read<physics::State>, Read<JumpInput>, Has<ArmorFlyEnabled>,
                              Without<Gliding, Climbing, Flying, Passenger>>
                            ready,
                        Query<Read<Gliding>, Read<physics::State>, Read<JumpInput>,
                              Maybe<ArmorFlyEnabled, Climbing, Flying, Instabuild, Passenger>>
                            gliders,
                        Change<GlideRequest> requests) {
        requests.clear();
        for (const auto [actor, state, jump] : ready.each()) {
            if (jump.pressed && !state.onGround && !state.inWater) {
                requests.put(actor, GlideRequest::Start);
            }
        }
        for (const auto [actor, gliding, state, jump] : gliders.each()) {
            const bool cancelled = jump.pressed && gliding.hearsJump() && !gliders.has<Instabuild>(actor);
            const bool blocked =
                state.onGround || state.inWater || gliders.hasAny<Climbing, Flying, Passenger>(actor);
            if (cancelled || blocked || !gliders.has<ArmorFlyEnabled>(actor)) {
                requests.put(actor, GlideRequest::Stop);
            }
        }
    }
}
