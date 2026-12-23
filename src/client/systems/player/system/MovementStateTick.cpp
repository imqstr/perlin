#include "client/systems/player/system/MovementStateTick.hpp"

#include "client/systems/player/system/CrawlActionSystem.hpp"
#include "client/systems/player/system/CrawlIntentSystem.hpp"
#include "client/systems/player/system/ForcedSneakSystem.hpp"
#include "client/systems/player/system/GlideActionSystem.hpp"
#include "client/systems/player/system/GlideIntentSystem.hpp"
#include "client/systems/player/system/GlideSteerSystem.hpp"
#include "client/systems/player/system/SwimActionSystem.hpp"
#include "client/systems/player/system/SwimIntentSystem.hpp"
#include "client/systems/player/system/UprightSystem.hpp"

namespace perlin::movement {
    namespace {
        using System = void (*)(entt::registry&);

        constexpr System systems[]{
            markUpright,        requestSwimming, requestCrawling,    forceSneaking, applySwimRequests,
            applyCrawlRequests, requestGliding,  applyGlideRequests, steerGliding,
        };
    }

    void tickMovementStates(entt::registry& actors) {
        for (const System system : systems) {
            system(actors);
        }
    }
}
