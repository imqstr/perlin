#include "client/systems/player/system/bedrock/MovementTick.hpp"

#include "client/systems/player/system/bedrock/travel/AccelerationSystem.hpp"
#include "client/systems/player/system/bedrock/travel/AirDragSystem.hpp"
#include "client/systems/player/system/bedrock/travel/BlockSlowdownSystem.hpp"
#include "client/systems/player/system/bedrock/travel/BubbleColumnSystem.hpp"
#include "client/systems/player/system/bedrock/decision/CameraSteeringSystem.hpp"
#include "client/systems/player/system/bedrock/travel/ClimbingSystem.hpp"
#include "client/systems/player/system/bedrock/travel/CollisionSystem.hpp"
#include "client/systems/player/system/bedrock/decision/CrawlActionSystem.hpp"
#include "client/systems/player/system/bedrock/decision/CrawlIntentSystem.hpp"
#include "client/systems/player/system/bedrock/travel/FlightTravelSystem.hpp"
#include "client/systems/player/system/bedrock/travel/FluidContactSystem.hpp"
#include "client/systems/player/system/bedrock/travel/FluidDragSystem.hpp"
#include "client/systems/player/system/bedrock/travel/FootingSystem.hpp"
#include "client/systems/player/system/bedrock/decision/ForbiddenFlightSystem.hpp"
#include "client/systems/player/system/bedrock/decision/ForcedSneakSystem.hpp"
#include "client/systems/player/system/bedrock/decision/ForwardPushSystem.hpp"
#include "client/systems/player/system/bedrock/travel/FreezingSystem.hpp"
#include "client/systems/player/system/bedrock/decision/GivenSizeSystem.hpp"
#include "client/systems/player/system/bedrock/decision/GlideActionSystem.hpp"
#include "client/systems/player/system/bedrock/decision/GlideBoostSystem.hpp"
#include "client/systems/player/system/bedrock/decision/GlideIntentSystem.hpp"
#include "client/systems/player/system/bedrock/decision/GlideSteerSystem.hpp"
#include "client/systems/player/system/bedrock/travel/GlideTravelSystem.hpp"
#include "client/systems/player/system/bedrock/travel/GravitySystem.hpp"
#include "client/systems/player/system/bedrock/decision/HeadInWaterSystem.hpp"
#include "client/systems/player/system/bedrock/decision/HeadroomSystem.hpp"
#include "client/systems/player/system/bedrock/travel/HoneySystem.hpp"
#include "client/systems/player/system/bedrock/travel/InsideBlockSystem.hpp"
#include "client/systems/player/system/bedrock/decision/ItemUseSlowdownSystem.hpp"
#include "client/systems/player/system/bedrock/travel/JumpDelaySystem.hpp"
#include "client/systems/player/system/bedrock/travel/JumpSystem.hpp"
#include "client/systems/player/system/bedrock/travel/JumpTriggerSystem.hpp"
#include "client/systems/player/system/bedrock/travel/LandingSystem.hpp"
#include "client/systems/player/system/bedrock/travel/LevitationSystem.hpp"
#include "client/systems/player/system/bedrock/travel/LiquidCurrentSystem.hpp"
#include "client/systems/player/system/bedrock/travel/LiquidExitSystem.hpp"
#include "client/systems/player/system/bedrock/decision/LookHeightSystem.hpp"
#include "client/systems/player/system/bedrock/decision/LowPoseSprintSystem.hpp"
#include "client/systems/player/system/bedrock/decision/MoveInputSystem.hpp"
#include "client/systems/player/system/bedrock/travel/MoveRequestSystem.hpp"
#include "client/systems/player/system/bedrock/travel/MoveSystem.hpp"
#include "client/systems/player/system/bedrock/travel/MovementEffectSystem.hpp"
#include "client/systems/player/system/bedrock/decision/OpenAboveSystem.hpp"
#include "client/systems/player/system/bedrock/travel/PassengerSystem.hpp"
#include "client/systems/player/system/bedrock/travel/PoseSystem.hpp"
#include "client/systems/player/system/bedrock/travel/ScaffoldingSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SneakActionSystem.hpp"
#include "client/systems/player/system/bedrock/travel/SneakEdgeSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SneakIntentSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SneakSpeedSystem.hpp"
#include "client/systems/player/system/bedrock/travel/SpinAttackSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintActionSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintIntentSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintTapSystem.hpp"
#include "client/systems/player/system/bedrock/travel/StepUpSystem.hpp"
#include "client/systems/player/system/bedrock/travel/StickySurfaceSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SwimActionSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SwimIntentSystem.hpp"
#include "client/systems/player/system/bedrock/travel/SwimSteeringSystem.hpp"
#include "client/systems/player/system/bedrock/travel/TravelEndSystem.hpp"
#include "client/systems/player/system/bedrock/travel/TravelIntentSystem.hpp"
#include "client/systems/player/system/bedrock/travel/TravelStartSystem.hpp"
#include "client/systems/player/system/bedrock/travel/TravelTypeSystem.hpp"
#include "client/systems/player/system/bedrock/decision/UprightSystem.hpp"
#include "client/systems/player/system/bedrock/decision/WaterContactSystem.hpp"
#include "client/systems/player/system/shared/FlightActionSystem.hpp"
#include "client/systems/player/system/shared/FlightIntentSystem.hpp"
#include "client/systems/player/system/shared/FlightTapSystem.hpp"
#include "client/systems/player/system/shared/SpectatorFlightSystem.hpp"

namespace perlin::movement {
    namespace {
        // Runs again for every tick that a correction replays, like the travel.
        constexpr System bedrockImmerse[]{
            system<senseHeadInWater>,
        };

        constexpr System bedrockSense[]{
            system<senseWater>,    system<senseHeadroom>,    system<senseOpenAbove>,
            system<senseClimbing>, system<senseScaffolding>,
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
            system<endGivenSize>,
        };

        constexpr System bedrockPrepare[]{
            system<findSpinTargets>,
            system<boostGlide>,
        };

        // Runs again for every tick that a correction replays.
        constexpr System bedrockTravel[]{
            system<startMovementEffects>,
            system<startTravel>,

            system<pushByCurrent>,
            system<touchFluids>,
            system<startSpinAttack>,
            system<takePose>,
            system<lowerEyes>,
            system<holdLadder>,
            system<feelGround>,

            system<steerFlight>,
            system<sinkInWater>,
            system<liftGliders>,
            system<descendScaffolding>,
            system<holdJump>,
            system<resetJumpDelay>,
            system<triggerJump>,
            system<climbScaffolding>,
            system<swimUp>,
            system<steerSwimming>,
            system<jumpFromGround>,

            system<chooseTravelType>,
            system<intendTravel>,
            system<accelerateInWater>,
            system<accelerateInLava>,
            system<glide>,
            system<accelerateWalking>,
            system<accelerateFlight>,
            system<leaveGround>,
            system<climbUp>,
            system<slowOnLadder>,

            system<requestMove>,
            system<flyThroughBlocks>,
            system<findObstacles>,
            system<stopAtEdge>,
            system<collideWithBlocks>,
            system<stepUp>,
            system<finishMove>,
            system<hitBlocks>,
            system<bounce>,

            system<climbWalls>,
            system<dragInWater>,
            system<dragInLava>,
            system<levitate>,
            system<applyGravity>,
            system<dragInAir>,
            system<dragFlight>,
            system<climbOutOfLiquid>,
            system<slowOnStickySurface>,
            system<ageJumpDelay>,

            system<endSpinAttack>,
            system<breakFallOnScaffolding>,
            system<senseInsideBlocks>,
            system<riseInBubbles>,
            system<slideOnHoney>,
            system<getStuckInBlocks>,

            system<ageMovementEffects>,
            system<lieDownToSwim>,
            system<rememberRotation>,
            system<releaseTeleported>,
            system<endTravel>,

            system<waitForTerrain>,
            system<seatPassengers>,
            system<freezeInPowderSnow>,
        };

        constexpr System bedrockPermission[]{
            system<startSpectatorFlight>,
            system<stopForbiddenFlight>,
            system<applyFlightRequests>,
        };
    }

    const MovementSystems bedrockMovement{
        .permission = bedrockPermission,
        .immerse = bedrockImmerse,
        .sense = bedrockSense,
        .tick = bedrockTick,
        .prepare = bedrockPrepare,
        .travel = bedrockTravel,
    };
}
