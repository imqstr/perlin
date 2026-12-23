#include "client/systems/player/system/MovementStateTick.hpp"

#include "client/systems/player/system/CrawlActionSystem.hpp"
#include "client/systems/player/system/CrawlIntentSystem.hpp"
#include "client/systems/player/system/FlightActionSystem.hpp"
#include "client/systems/player/system/FlightIntentSystem.hpp"
#include "client/systems/player/system/FlightPermissionSystem.hpp"
#include "client/systems/player/system/FlightTapSystem.hpp"
#include "client/systems/player/system/ForcedSneakSystem.hpp"
#include "client/systems/player/system/GlideActionSystem.hpp"
#include "client/systems/player/system/GlideIntentSystem.hpp"
#include "client/systems/player/system/GlideSteerSystem.hpp"
#include "client/systems/player/system/SwimActionSystem.hpp"
#include "client/systems/player/system/SwimIntentSystem.hpp"
#include "client/systems/player/system/UprightSystem.hpp"

#include <span>

namespace perlin::movement {
    namespace {
        constexpr System systems[]{
            system<ageFlightTaps>,  system<requestFlight>,      system<applyFlightRequests>,
            system<markUpright>,    system<requestSwimming>,    system<requestCrawling>,
            system<forceSneaking>,  system<applySwimRequests>,  system<applyCrawlRequests>,
            system<requestGliding>, system<applyGlideRequests>, system<steerGliding>,
        };

        constexpr System javaSystems[]{
            system<ageFlightTaps>,
            system<requestFlight>,
            system<applyFlightRequests>,
        };

        constexpr System permissionSystems[]{
            system<enforceFlightPermission>,
            system<applyFlightRequests>,
        };

        void run(std::span<const System> list, entt::registry& actors) {
            for (const System system : list) {
                system(actors);
            }
        }
    }

    void tickMovementStates(entt::registry& actors) {
        run(systems, actors);
    }

    void tickJavaMovementStates(entt::registry& actors) {
        run(javaSystems, actors);
    }

    void updateFlightPermission(entt::registry& actors) {
        run(permissionSystems, actors);
    }
}
