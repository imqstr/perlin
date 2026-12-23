#include "client/systems/player/system/JavaMovementTick.hpp"

#include "client/systems/player/system/FlightActionSystem.hpp"
#include "client/systems/player/system/FlightIntentSystem.hpp"
#include "client/systems/player/system/FlightLandingSystem.hpp"
#include "client/systems/player/system/FlightTapSystem.hpp"
#include "client/systems/player/system/HorseJumpSystem.hpp"
#include "client/systems/player/system/JavaBoatSystem.hpp"
#include "client/systems/player/system/JavaControlsSystem.hpp"
#include "client/systems/player/system/JavaGlideSystem.hpp"
#include "client/systems/player/system/JavaRestSystem.hpp"
#include "client/systems/player/system/JavaSeatSystem.hpp"
#include "client/systems/player/system/JavaSprintSystem.hpp"
#include "client/systems/player/system/JavaWalkSystem.hpp"
#include "client/systems/player/system/PistonPushSystem.hpp"
#include "client/systems/player/system/SpectatorFlightSystem.hpp"

#include <utility>

namespace perlin::movement {
    namespace {
        constexpr System permission[]{
            system<startSpectatorFlight>,
            system<applyFlightRequests>,
        };

        constexpr System tick189[]{
            system<sprintJava189>,       system<ageFlightTaps>,  system<requestFlight>,
            system<applyFlightRequests>, system<settleControls>, system<chargeHorseJump>,
            system<keepStill>,           system<takeSeats>,      system<walkJava189>,
            system<landFlight>,
        };

        constexpr System tick1122[]{
            system<sprintJava1122>,       system<ageFlightTaps>,     system<requestFlight>,
            system<applyFlightRequests>,  system<settleControls>,    system<chargeHorseJump>,
            system<requestJava1122Glide>, system<followServerGlide>, system<keepStill>,
            system<lieDownJava1122>,      system<boardBoats>,        system<rowJava1122Boats>,
            system<sitInJava1122Boats>,   system<takeSeats>,         system<walkJava1122>,
            system<boostGliders>,         system<landFlight>,
        };

        constexpr System tick1201[]{
            system<sprintJava1201>,      system<ageFlightTaps>,      system<requestFlight>,
            system<applyFlightRequests>, system<settleControls>,     system<chargeHorseJump>,
            system<endJava1201Glide>,    system<startJava1201Glide>, system<keepStill>,
            system<boardBoats>,          system<rowJava1201Boats>,   system<sitInJava1201Boats>,
            system<takeSeats>,           system<walkJava1201>,       system<boostGliders>,
            system<landFlight>,
        };

        constexpr System afterMove1201[]{
            system<pushByPistons>,
        };

        const MovementSystems java189{.permission = permission, .tick = tick189};
        const MovementSystems java1122{.permission = permission, .tick = tick1122};
        const MovementSystems java1201{
            .permission = permission, .tick = tick1201, .afterMove = afterMove1201};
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
