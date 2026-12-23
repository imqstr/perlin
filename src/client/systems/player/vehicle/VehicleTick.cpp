#include "client/systems/player/vehicle/VehicleTick.hpp"

#include "client/systems/player/system/TravelSystem.hpp"
#include "client/systems/player/vehicle/system/BoatBuoyancySystem.hpp"
#include "client/systems/player/vehicle/system/BoatControlSystem.hpp"
#include "client/systems/player/vehicle/system/BoatFrictionSystem.hpp"
#include "client/systems/player/vehicle/system/BoatGravitySystem.hpp"
#include "client/systems/player/vehicle/system/BoatMoveSystem.hpp"
#include "client/systems/player/vehicle/system/BoatPaddleSystem.hpp"
#include "client/systems/player/vehicle/system/HorseBuoyancySystem.hpp"
#include "client/systems/player/vehicle/system/HorseJumpActionSystem.hpp"
#include "client/systems/player/vehicle/system/HorseJumpChargeSystem.hpp"
#include "client/systems/player/vehicle/system/HorseTravelInputSystem.hpp"
#include "client/systems/player/vehicle/system/HorseTurnSystem.hpp"

namespace perlin::movement::vehicle {
    namespace {
        constexpr System systems[]{
            system<chargeHorseJumps>, system<rowBoats>,      system<turnHorses>, system<prepareHorseTravel>,
            system<slowBoats>,        system<steerBoats>,    system<moveBoats>,  system<jumpHorses>,
            system<travel>,           system<pullBoatsDown>, system<floatBoats>, system<floatHorses>,
        };
    }

    const std::span<const System> vehicleTick = systems;
}
