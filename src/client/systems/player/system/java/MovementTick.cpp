#include "client/systems/player/system/java/MovementTick.hpp"

#include "client/systems/player/system/shared/FlightActionSystem.hpp"
#include "client/systems/player/system/shared/FlightIntentSystem.hpp"
#include "client/systems/player/system/shared/FlightTapSystem.hpp"
#include "client/systems/player/system/shared/SpectatorFlightSystem.hpp"
#include "client/systems/player/system/java/AccelerationSystem.hpp"
#include "client/systems/player/system/java/BlockContactSystem.hpp"
#include "client/systems/player/system/java/BlockEscapeSystem.hpp"
#include "client/systems/player/system/java/BoatSystem.hpp"
#include "client/systems/player/system/java/CollisionSystem.hpp"
#include "client/systems/player/system/java/DragSystem.hpp"
#include "client/systems/player/system/java/FlightLandingSystem.hpp"
#include "client/systems/player/system/java/FluidExitSystem.hpp"
#include "client/systems/player/system/java/GlideSystem.hpp"
#include "client/systems/player/system/java/GlideTravelSystem.hpp"
#include "client/systems/player/system/java/GravitySystem.hpp"
#include "client/systems/player/system/java/HorseJumpSystem.hpp"
#include "client/systems/player/system/java/JumpSystem.hpp"
#include "client/systems/player/system/java/LadderSystem.hpp"
#include "client/systems/player/system/java/LandingSystem.hpp"
#include "client/systems/player/system/java/LavaSystem.hpp"
#include "client/systems/player/system/java/MoveInputSystem.hpp"
#include "client/systems/player/system/java/PistonPush1201System.hpp"
#include "client/systems/player/system/java/PoseSystem.hpp"
#include "client/systems/player/system/java/RestSystem.hpp"
#include "client/systems/player/system/java/SeatSystem.hpp"
#include "client/systems/player/system/java/SprintSystem.hpp"
#include "client/systems/player/system/java/StrideSystem.hpp"
#include "client/systems/player/system/java/WalkDistanceSystem.hpp"
#include "client/systems/player/system/java/WaterSystem.hpp"
#include "world/movement/java/1.12.2/ShulkerLid.hpp"
#include "world/movement/java/1.20.1/ShulkerLid.hpp"

#include <utility>

namespace perlin::movement {
    namespace {
        constexpr System permission[]{
            system<startSpectatorFlight>,
            system<applyFlightRequests>,
        };

        constexpr System tick189[]{
            system<rememberJavaFlight>,  system<endLongJava189Sprint>, system<ageJava189SprintTaps>,
            system<sprintJava189>,       system<ageFlightTaps>,        system<requestFlight>,
            system<applyFlightRequests>, system<chargeHorseJump>,      system<keepStill>,
            system<takeSeats>,
        };

        constexpr System travel189[]{
            // Surroundings
            system<liftJava189Spectator>,
            system<senseJava189Water>,
            system<senseJava189Lava>,
            system<senseJavaLadder>,
            system<escapeJava189Blocks>,
            // Speed
            system<climbInJava189Flight>,
            system<dropJava189Drift>,
            system<coolJava189Jump>,
            system<jumpJava189>,
            system<readJava189Stick>,
            system<slowJavaItemUse>,
            system<dampJavaMove>,
            system<faceJava189>,
            system<accelerateJava189Flight>,
            system<accelerateJava189Swim>,
            system<accelerateJava189InLava>,
            system<accelerateJava189Walk>,
            system<updateJava189AirSpeed>,
            system<clingToJava189Ladder>,
            // Move
            system<beginJavaStride>,
            system<pullOutOfJavaBlock>,
            system<stopAtJava189Edge>,
            system<collideJava189>,
            system<moveJava189Spectator>,
            system<enterJava189Water>,
            system<countJavaFall>,
            system<stopAtJavaWalls>,
            system<landJava189>,
            system<slowOnJava189Slime>,
            system<touchJava189Blocks>,
            // Speed that is left
            system<climbJava189Ladder>,
            system<fallJava189>,
            system<slowJavaWalk>,
            system<slowJavaFlight>,
            system<slowInJava189Water>,
            system<slowInJava189Lava>,
            system<leaveJava189Fluid>,
            system<landFlight>,
        };

        constexpr System tick1122[]{
            system<rememberJavaFlight>, system<ageJava189SprintTaps>,
            system<sprintJava1122>,     system<ageFlightTaps>,
            system<requestFlight>,      system<applyFlightRequests>,
            system<chargeHorseJump>,    system<requestJava1122Glide>,
            system<followServerGlide>,  system<keepStill>,
            system<lieDownJava1122>,    system<boardBoats>,
            system<leaveJavaBoats>,     system<takeJava1122Oars>,
            system<floatJava1122Boats>, system<rowJavaBoats>,
            system<moveJava1122Boats>,  system<reportJavaBoats>,
            system<sitInJava1122Boats>, system<takeSeats>,
        };

        constexpr System travel1122[]{
            // Surroundings
            system<liftJava189Spectator>,
            system<senseJava189Water>,
            system<senseJava189Lava>,
            system<senseJavaLadder>,
            system<escapeJava189Blocks>,
            // Speed
            system<climbInJava189Flight>,
            system<dropJava1122Drift>,
            system<coolJava189Jump>,
            system<jumpJava189>,
            system<readJava189Stick>,
            system<slowJavaItemUse>,
            system<dampJavaMove>,
            system<faceJava1122>,
            system<accelerateJava189Flight>,
            system<accelerateJava189Swim>,
            system<accelerateJava189InLava>,
            system<accelerateJava189Walk>,
            system<updateJava189AirSpeed>,
            system<steerJava1122Glide>,
            system<clingToJava189Ladder>,
            // Move
            system<beginJavaStride>,
            system<pullOutOfJavaBlock>,
            system<stopAtJava1122Edge>,
            system<collideJava189>,
            system<moveJava189Spectator>,
            system<enterJava189Water>,
            system<countJavaFall>,
            system<stopAtJavaWalls>,
            system<landJava189>,
            system<slowOnJava189Slime>,
            system<touchJava189Blocks>,
            // Speed that is left
            system<climbJava189Ladder>,
            system<levitateJava>,
            system<fallJava1122>,
            system<slowJavaWalk>,
            system<slowJavaFlight>,
            system<slowInJava189Water>,
            system<slowInJava189Lava>,
            system<leaveJava189Fluid>,
            // Afterwards
            system<poseJava1122>,
            system<measureJava1122Walk>,
            system<boostJavaGliders>,
            system<landFlight>,
        };

        constexpr System tick1201[]{
            system<ageJava1201SprintTaps>,
            system<sprintJava1201>,
            system<ageFlightTaps>,
            system<requestFlight>,
            system<applyFlightRequests>,
            system<chargeHorseJump>,
            system<endJava1201Glide>,
            system<startJava1201Glide>,
            system<keepStill>,
            system<boardBoats>,
            system<leaveJavaBoats>,
            system<takeJava1201Oars>,
            system<pushJava1201Boats>,
            system<floatJava1201Boats>,
            system<rowJavaBoats>,
            system<moveJava1201Boats>,
            system<dropLostJava1201Boats>,
            system<reportJavaBoats>,
            system<sitInJava1201Boats>,
            system<takeSeats>,
        };

        constexpr System travel1201[]{
            // Surroundings
            system<sitUpJava1201>,
            system<senseJava1201Water>,
            system<senseJava1201Lava>,
            system<senseJavaLadder>,
            system<stopJava1201Glide>,
            // Speed
            system<dropJava1122Drift>,
            system<sinkInJava1201Water>,
            system<coolJava1201Jump>,
            system<jumpInJava1201Fluid>,
            system<weighJava1201>,
            system<readJava1201Stick>,
            system<slowJavaItemUse>,
            system<dampJavaMove>,
            system<escapeJava1201Blocks>,
            system<swimJava1201>,
            system<faceJava1122>,
            system<steerJava1201Glide>,
            system<steerJava1201Swim>,
            system<accelerateJava1201Swim>,
            system<accelerateJava1201Flight>,
            system<accelerateJava1201InLava>,
            system<jumpJava1201>,
            system<accelerateJava1201Walk>,
            system<clingToJava1201Ladder>,
            // Move
            system<beginJavaStride>,
            system<pullOutOfJavaBlock>,
            system<stopAtJava1201Edge>,
            system<collideJava1201>,
            system<moveJava1201Spectator>,
            system<measureJava1201Walk>,
            system<countJavaFall>,
            system<stopAtJavaWalls>,
            system<landJava1201>,
            system<slowOnJava1201Slime>,
            system<touchJava1201Blocks>,
            system<slowOnJava1201Block>,
            // Speed that is left
            system<climbJava1201Ladder>,
            system<levitateJava>,
            system<fallJava1201>,
            system<slowJavaWalk>,
            system<slowJavaFlight>,
            system<slowInJava1201Water>,
            system<slowInJava1201Lava>,
            system<leaveJava1201Fluid>,
            // Afterwards
            system<landJava1201Glide>,
            system<poseJava1201>,
            system<boostJavaGliders>,
            system<landFlight>,
        };

        constexpr System afterMove1201[]{
            system<pushByPistons>,
        };

        constexpr System carry1122[]{
            system<pullOutOfJavaBlock>, system<collideJava189>,     system<enterJava189Water>,
            system<countJavaFall>,      system<stopAtJavaWalls>,    system<landJava189>,
            system<slowOnJava189Slime>, system<touchJava189Blocks>,
        };

        constexpr System carry1201[]{
            system<pullOutOfJavaBlock>,  system<collideJava1201>,     system<countJavaFall>,
            system<stopAtJavaWalls>,     system<landJava1201>,        system<slowOnJava1201Slime>,
            system<touchJava1201Blocks>, system<slowOnJava1201Block>,
        };

        const MovementSystems java189{.permission = permission, .tick = tick189, .travel = travel189};
        const MovementSystems java1122{.permission = permission,
                                       .tick = tick1122,
                                       .travel = travel1122,
                                       .lidPush = physics::java1122::LidPush,
                                       .carry = carry1122};
        const MovementSystems java1201{.permission = permission,
                                       .tick = tick1201,
                                       .travel = travel1201,
                                       .afterMove = afterMove1201,
                                       .lidPush = physics::java1201::LidPush,
                                       .carry = carry1201};
    }

    const MovementSystems& javaMovement(java::Version version) {
        switch (version) {
        case java::Version::Release189:
            return java189;
        case java::Version::Release1122:
            return java1122;
        case java::Version::Release1201:
            return java1201;
        }
        std::unreachable();
    }
}
