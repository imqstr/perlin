#include "client/systems/player/system/MovementStateTick.hpp"

#include "client/systems/player/system/CameraSteeringSystem.hpp"
#include "client/systems/player/system/ClimbingSystem.hpp"
#include "client/systems/player/system/CrawlActionSystem.hpp"
#include "client/systems/player/system/CrawlIntentSystem.hpp"
#include "client/systems/player/system/FlightActionSystem.hpp"
#include "client/systems/player/system/FlightIntentSystem.hpp"
#include "client/systems/player/system/FlightTapSystem.hpp"
#include "client/systems/player/system/ForbiddenFlightSystem.hpp"
#include "client/systems/player/system/ForcedSneakSystem.hpp"
#include "client/systems/player/system/ForwardPushSystem.hpp"
#include "client/systems/player/system/FreezingSystem.hpp"
#include "client/systems/player/system/GlideActionSystem.hpp"
#include "client/systems/player/system/GlideBoostSystem.hpp"
#include "client/systems/player/system/GlideIntentSystem.hpp"
#include "client/systems/player/system/GlideSteerSystem.hpp"
#include "client/systems/player/system/HeadInWaterSystem.hpp"
#include "client/systems/player/system/HeadroomSystem.hpp"
#include "client/systems/player/system/ItemUseSlowdownSystem.hpp"
#include "client/systems/player/system/JumpGaitSystem.hpp"
#include "client/systems/player/system/LookHeightSystem.hpp"
#include "client/systems/player/system/LowPoseSprintSystem.hpp"
#include "client/systems/player/system/MoveInputSystem.hpp"
#include "client/systems/player/system/OpenAboveSystem.hpp"
#include "client/systems/player/system/PassengerSystem.hpp"
#include "client/systems/player/system/RiptideSystem.hpp"
#include "client/systems/player/system/ScaffoldingSystem.hpp"
#include "client/systems/player/system/SneakActionSystem.hpp"
#include "client/systems/player/system/SneakIntentSystem.hpp"
#include "client/systems/player/system/SneakSpeedSystem.hpp"
#include "client/systems/player/system/SpectatorFlightSystem.hpp"
#include "client/systems/player/system/SprintActionSystem.hpp"
#include "client/systems/player/system/SprintIntentSystem.hpp"
#include "client/systems/player/system/SprintTapSystem.hpp"
#include "client/systems/player/system/SwimActionSystem.hpp"
#include "client/systems/player/system/SwimIntentSystem.hpp"
#include "client/systems/player/system/TravelInputSystem.hpp"
#include "client/systems/player/system/TravelSystem.hpp"
#include "client/systems/player/system/UprightSystem.hpp"
#include "client/systems/player/system/WaterContactSystem.hpp"

namespace perlin::movement {
    namespace {
        constexpr System bedrockSense[]{
            system<senseWater>,     system<senseHeadInWater>, system<senseHeadroom>,
            system<senseOpenAbove>, system<senseClimbing>,    system<senseScaffolding>,
        };

        constexpr System bedrockTick[]{
            system<scaleMoveInput>,      system<steerByCamera>,       system<slowItemUse>,
            system<updateSneakSpeed>,    system<pushForward>,         system<measureLookHeight>,
            system<ageSprintTaps>,       system<requestSprinting>,    system<ageFlightTaps>,
            system<requestFlight>,       system<applyFlightRequests>, system<markUpright>,
            system<requestSwimming>,     system<requestCrawling>,     system<forceSneaking>,
            system<applySwimRequests>,   system<applyCrawlRequests>,  system<requestGliding>,
            system<applyGlideRequests>,  system<steerGliding>,        system<refuseLowSprint>,
            system<applySprintRequests>, system<requestSneaking>,     system<applySneakRequests>,
        };

        constexpr System bedrockPrepare[]{
            system<senseHeadInWater>,
            system<prepareTravel>,
            system<startRiptide>,
            system<boostGlide>,
        };

        constexpr System bedrockTravel[]{
            system<travel>,         system<waitForTerrain>,     system<seatPassengers>,
            system<updateJumpGait>, system<freezeInPowderSnow>,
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

    const MovementSystems bedrockMovement{
        .permission = bedrockPermission,
        .sense = bedrockSense,
        .tick = bedrockTick,
        .prepare = bedrockPrepare,
        .travel = bedrockTravel,
    };
    const MovementSystems javaMovement{
        .permission = javaPermission,
        .tick = javaTick,
    };
}
