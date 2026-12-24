#include "client/systems/player/system/bedrock/vehicle/VehicleTick.hpp"

#include "client/systems/player/system/bedrock/MovementTick.hpp"
#include "client/systems/player/system/bedrock/vehicle/BoatBuoyancySystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/BoatControlSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/BoatFrictionSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/BoatGravitySystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/BoatMoveSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/BoatPaddleSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/HorseBuoyancySystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/HorseJumpActionSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/HorseJumpChargeSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/HorseTravelInputSystem.hpp"
#include "client/systems/player/system/bedrock/vehicle/HorseTurnSystem.hpp"

namespace perlin::movement::vehicle {
    namespace {
        constexpr System steer[]{
            system<chargeHorseJumps>, system<rowBoats>,   system<turnHorses>, system<prepareHorseTravel>,
            system<slowBoats>,        system<steerBoats>, system<moveBoats>,  system<jumpHorses>,
        };
        constexpr System settle[]{
            system<pullBoatsDown>,
            system<floatBoats>,
            system<floatHorses>,
        };
    }

    void tickVehicles(entt::registry& vehicles) {
        ecs::run(steer, vehicles);
        // A horse moves like a player.
        ecs::run(bedrockMovement.travel, vehicles);
        ecs::run(settle, vehicles);
    }
}
