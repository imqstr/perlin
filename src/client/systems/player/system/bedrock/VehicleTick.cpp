#include "client/systems/player/system/bedrock/VehicleTick.hpp"

#include "client/systems/player/system/bedrock/TravelSystem.hpp"
#include "client/systems/player/system/bedrock/BoatBuoyancySystem.hpp"
#include "client/systems/player/system/bedrock/BoatControlSystem.hpp"
#include "client/systems/player/system/bedrock/BoatFrictionSystem.hpp"
#include "client/systems/player/system/bedrock/BoatGravitySystem.hpp"
#include "client/systems/player/system/bedrock/BoatMoveSystem.hpp"
#include "client/systems/player/system/bedrock/BoatPaddleSystem.hpp"
#include "client/systems/player/system/bedrock/HorseBuoyancySystem.hpp"
#include "client/systems/player/system/bedrock/HorseJumpActionSystem.hpp"
#include "client/systems/player/system/bedrock/HorseJumpChargeSystem.hpp"
#include "client/systems/player/system/bedrock/HorseTravelInputSystem.hpp"
#include "client/systems/player/system/bedrock/HorseTurnSystem.hpp"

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
