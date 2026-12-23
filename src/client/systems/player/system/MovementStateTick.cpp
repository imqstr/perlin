#include "client/systems/player/system/MovementStateTick.hpp"

#include "client/systems/player/system/GlideActionSystem.hpp"
#include "client/systems/player/system/GlideIntentSystem.hpp"
#include "client/systems/player/system/GlideSteerSystem.hpp"

namespace perlin::movement {
    namespace {
        using System = void (*)(entt::registry&);

        constexpr System systems[]{
            requestGliding,
            applyGlideRequests,
            steerGliding,
        };
    }

    void tickMovementStates(entt::registry& actors) {
        for (const System system : systems) {
            system(actors);
        }
    }
}
