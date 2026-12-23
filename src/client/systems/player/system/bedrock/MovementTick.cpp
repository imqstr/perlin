#include "client/systems/player/system/bedrock/MovementTick.hpp"

#include "client/systems/player/system/bedrock/AccelerationSystem.hpp"
#include "client/systems/player/system/bedrock/AirDragSystem.hpp"
#include "client/systems/player/system/bedrock/BlockSlowdownSystem.hpp"
#include "client/systems/player/system/bedrock/BubbleColumnSystem.hpp"
#include "client/systems/player/system/bedrock/CameraSteeringSystem.hpp"
#include "client/systems/player/system/bedrock/ClimbingSystem.hpp"
#include "client/systems/player/system/bedrock/CollisionSystem.hpp"
#include "client/systems/player/system/bedrock/CrawlActionSystem.hpp"
#include "client/systems/player/system/bedrock/CrawlIntentSystem.hpp"
#include "client/systems/player/system/bedrock/FlightTravelSystem.hpp"
#include "client/systems/player/system/bedrock/FluidContactSystem.hpp"
#include "client/systems/player/system/bedrock/FluidDragSystem.hpp"
#include "client/systems/player/system/bedrock/FootingSystem.hpp"
#include "client/systems/player/system/bedrock/ForbiddenFlightSystem.hpp"
#include "client/systems/player/system/bedrock/ForcedSneakSystem.hpp"
#include "client/systems/player/system/bedrock/ForwardPushSystem.hpp"
#include "client/systems/player/system/bedrock/FreezingSystem.hpp"
#include "client/systems/player/system/bedrock/GlideActionSystem.hpp"
#include "client/systems/player/system/bedrock/GlideBoostSystem.hpp"
#include "client/systems/player/system/bedrock/GlideIntentSystem.hpp"
#include "client/systems/player/system/bedrock/GlideSteerSystem.hpp"
#include "client/systems/player/system/bedrock/GlideTravelSystem.hpp"
#include "client/systems/player/system/bedrock/GravitySystem.hpp"
#include "client/systems/player/system/bedrock/HeadInWaterSystem.hpp"
#include "client/systems/player/system/bedrock/HeadroomSystem.hpp"
#include "client/systems/player/system/bedrock/HoneySystem.hpp"
#include "client/systems/player/system/bedrock/InsideBlockSystem.hpp"
#include "client/systems/player/system/bedrock/ItemUseSlowdownSystem.hpp"
#include "client/systems/player/system/bedrock/JumpDelaySystem.hpp"
#include "client/systems/player/system/bedrock/JumpGaitSystem.hpp"
#include "client/systems/player/system/bedrock/JumpSystem.hpp"
#include "client/systems/player/system/bedrock/JumpTriggerSystem.hpp"
#include "client/systems/player/system/bedrock/LandingSystem.hpp"
#include "client/systems/player/system/bedrock/LevitationSystem.hpp"
#include "client/systems/player/system/bedrock/LiquidCurrentSystem.hpp"
#include "client/systems/player/system/bedrock/LiquidExitSystem.hpp"
#include "client/systems/player/system/bedrock/LookHeightSystem.hpp"
#include "client/systems/player/system/bedrock/LowPoseSprintSystem.hpp"
#include "client/systems/player/system/bedrock/MoveInputSystem.hpp"
#include "client/systems/player/system/bedrock/MoveRequestSystem.hpp"
#include "client/systems/player/system/bedrock/MoveSystem.hpp"
#include "client/systems/player/system/bedrock/MovementEffectSystem.hpp"
#include "client/systems/player/system/bedrock/OpenAboveSystem.hpp"
#include "client/systems/player/system/bedrock/PassengerSystem.hpp"
#include "client/systems/player/system/bedrock/PoseSystem.hpp"
#include "client/systems/player/system/bedrock/ScaffoldingSystem.hpp"
#include "client/systems/player/system/bedrock/SneakActionSystem.hpp"
#include "client/systems/player/system/bedrock/SneakEdgeSystem.hpp"
#include "client/systems/player/system/bedrock/SneakIntentSystem.hpp"
#include "client/systems/player/system/bedrock/SneakSpeedSystem.hpp"
#include "client/systems/player/system/bedrock/SpinAttackSystem.hpp"
#include "client/systems/player/system/bedrock/SprintActionSystem.hpp"
#include "client/systems/player/system/bedrock/SprintIntentSystem.hpp"
#include "client/systems/player/system/bedrock/SprintTapSystem.hpp"
#include "client/systems/player/system/bedrock/StepUpSystem.hpp"
#include "client/systems/player/system/bedrock/StickySurfaceSystem.hpp"
#include "client/systems/player/system/bedrock/SwimActionSystem.hpp"
#include "client/systems/player/system/bedrock/SwimIntentSystem.hpp"
#include "client/systems/player/system/bedrock/SwimSteeringSystem.hpp"
#include "client/systems/player/system/bedrock/TravelEndSystem.hpp"
#include "client/systems/player/system/bedrock/TravelIntentSystem.hpp"
#include "client/systems/player/system/bedrock/TravelStartSystem.hpp"
#include "client/systems/player/system/bedrock/TravelTypeSystem.hpp"
#include "client/systems/player/system/bedrock/UprightSystem.hpp"
#include "client/systems/player/system/bedrock/WaterContactSystem.hpp"
#include "client/systems/player/system/shared/FlightActionSystem.hpp"
#include "client/systems/player/system/shared/FlightIntentSystem.hpp"
#include "client/systems/player/system/shared/FlightTapSystem.hpp"
#include "client/systems/player/system/shared/SpectatorFlightSystem.hpp"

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
            system<findSpinTargets>,
            system<boostGlide>,
        };

        // Runs again for every tick that a correction replays.
        constexpr System bedrockTravel[]{
            system<startMovementEffects>,
            system<startTravel>,
            system<startSpinAttack>,

            system<liftGliders>,
            system<pushByCurrent>,
            system<touchFluids>,
            system<takePose>,
            system<holdLadder>,
            system<feelGround>,

            system<steerFlight>,
            system<descendScaffolding>,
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
            system<sinkInWater>,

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
            system<updateJumpGait>,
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
        .sense = bedrockSense,
        .tick = bedrockTick,
        .prepare = bedrockPrepare,
        .travel = bedrockTravel,
    };
}
