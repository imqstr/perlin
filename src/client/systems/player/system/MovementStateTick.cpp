#include "client/systems/player/system/MovementStateTick.hpp"

#include "client/systems/player/system/CrawlActionSystem.hpp"
#include "client/systems/player/system/CrawlIntentSystem.hpp"
#include "client/systems/player/system/FlightActionSystem.hpp"
#include "client/systems/player/system/FlightIntentSystem.hpp"
#include "client/systems/player/system/FlightTapSystem.hpp"
#include "client/systems/player/system/ForbiddenFlightSystem.hpp"
#include "client/systems/player/system/ForcedSneakSystem.hpp"
#include "client/systems/player/system/GlideActionSystem.hpp"
#include "client/systems/player/system/GlideIntentSystem.hpp"
#include "client/systems/player/system/GlideSteerSystem.hpp"
#include "client/systems/player/system/SpectatorFlightSystem.hpp"
#include "client/systems/player/system/SwimActionSystem.hpp"
#include "client/systems/player/system/SwimIntentSystem.hpp"
#include "client/systems/player/system/UprightSystem.hpp"

namespace perlin::movement {
    namespace {
        constexpr System bedrockTick[]{
            system<ageFlightTaps>,  system<requestFlight>,      system<applyFlightRequests>,
            system<markUpright>,    system<requestSwimming>,    system<requestCrawling>,
            system<forceSneaking>,  system<applySwimRequests>,  system<applyCrawlRequests>,
            system<requestGliding>, system<applyGlideRequests>, system<steerGliding>,
        };

        constexpr System javaTick[]{
            system<ageFlightTaps>,
            system<requestFlight>,
            system<applyFlightRequests>,
        };

        constexpr System bedrockPermission[]{
            system<startSpectatorFlight>,
            system<stopForbiddenFlight>,
            system<applyFlightRequests>,
        };

        constexpr System javaPermission[]{
            system<startSpectatorFlight>,
            system<applyFlightRequests>,
        };
    }

    const MovementSystems bedrockMovement{bedrockPermission, bedrockTick};
    const MovementSystems javaMovement{javaPermission, javaTick};
}
