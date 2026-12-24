#include "client/systems/player/system/bedrock/MovementTick.hpp"

#include "client/systems/player/system/bedrock/CameraSteeringSystem.hpp"
#include "client/systems/player/system/bedrock/ClimbingSystem.hpp"
#include "client/systems/player/system/bedrock/CrawlActionSystem.hpp"
#include "client/systems/player/system/bedrock/CrawlIntentSystem.hpp"
#include "client/systems/player/system/shared/FlightActionSystem.hpp"
#include "client/systems/player/system/shared/FlightIntentSystem.hpp"
#include "client/systems/player/system/shared/FlightTapSystem.hpp"
#include "client/systems/player/system/bedrock/ForbiddenFlightSystem.hpp"
#include "client/systems/player/system/bedrock/ForcedSneakSystem.hpp"
#include "client/systems/player/system/bedrock/ForwardPushSystem.hpp"
#include "client/systems/player/system/bedrock/FreezingSystem.hpp"
#include "client/systems/player/system/bedrock/GlideActionSystem.hpp"
#include "client/systems/player/system/bedrock/GlideBoostSystem.hpp"
#include "client/systems/player/system/bedrock/GlideIntentSystem.hpp"
#include "client/systems/player/system/bedrock/GlideSteerSystem.hpp"
#include "client/systems/player/system/bedrock/HeadInWaterSystem.hpp"
#include "client/systems/player/system/bedrock/HeadroomSystem.hpp"
#include "client/systems/player/system/bedrock/ItemUseSlowdownSystem.hpp"
#include "client/systems/player/system/bedrock/JumpGaitSystem.hpp"
#include "client/systems/player/system/bedrock/LookHeightSystem.hpp"
#include "client/systems/player/system/bedrock/LowPoseSprintSystem.hpp"
#include "client/systems/player/system/bedrock/MoveInputSystem.hpp"
#include "client/systems/player/system/bedrock/OpenAboveSystem.hpp"
#include "client/systems/player/system/bedrock/PassengerSystem.hpp"
#include "client/systems/player/system/bedrock/RiptideSystem.hpp"
#include "client/systems/player/system/bedrock/ScaffoldingSystem.hpp"
#include "client/systems/player/system/bedrock/SneakActionSystem.hpp"
#include "client/systems/player/system/bedrock/SneakIntentSystem.hpp"
#include "client/systems/player/system/bedrock/SneakSpeedSystem.hpp"
#include "client/systems/player/system/shared/SpectatorFlightSystem.hpp"
#include "client/systems/player/system/bedrock/SprintActionSystem.hpp"
#include "client/systems/player/system/bedrock/SprintIntentSystem.hpp"
#include "client/systems/player/system/bedrock/SprintTapSystem.hpp"
#include "client/systems/player/system/bedrock/SwimActionSystem.hpp"
#include "client/systems/player/system/bedrock/SwimIntentSystem.hpp"
#include "client/systems/player/system/bedrock/TravelInputSystem.hpp"
#include "client/systems/player/system/bedrock/TravelSystem.hpp"
#include "client/systems/player/system/bedrock/UprightSystem.hpp"
#include "client/systems/player/system/bedrock/WaterContactSystem.hpp"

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

        constexpr System bedrockPermission[]{
            system<startSpectatorFlight>,
            system<stopForbiddenFlight>,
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
}
