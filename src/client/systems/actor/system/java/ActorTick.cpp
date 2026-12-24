#include "client/systems/actor/system/java/ActorTick.hpp"

#include "client/systems/actor/system/java/BoatRowingSystem.hpp"
#include "client/systems/actor/system/java/FallingSystem.hpp"
#include "client/systems/actor/system/java/ProjectileSystem.hpp"
#include "client/systems/actor/system/java/VehicleDriftSystem.hpp"
#include "client/systems/actor/system/shared/AnimalPoseSystem.hpp"
#include "client/systems/actor/system/shared/DroppedItemSystem.hpp"
#include "client/systems/actor/system/shared/FlightHistorySystem.hpp"
#include "client/systems/actor/system/shared/InterpolationSystem.hpp"
#include "client/systems/actor/system/shared/MobStateSystem.hpp"
#include "client/systems/actor/system/shared/SquishSystem.hpp"
#include "client/systems/actor/system/shared/StartTickSystem.hpp"

namespace perlin::entity {
    namespace {
        constexpr System release189[]{
            system<startTick>,   system<squish>,       system<tickMobStates>,    system<driftVehicles>,
            system<interpolate>, system<recordFlight>, system<moveDroppedItems>, system<flyJavaProjectiles>,
            system<fallJava>,    poseAnimals,
        };

        constexpr System withPaddles[]{
            system<startTick>,   system<rowBoats>,     system<squish>,           system<tickMobStates>,
            system<interpolate>, system<recordFlight>, system<moveDroppedItems>, system<flyJavaProjectiles>,
            system<fallJava>,    poseAnimals,
        };
    }

    std::span<const System> javaActorSystems(java::Version version) {
        return version == java::Version::Release189 ? std::span<const System>(release189) : withPaddles;
    }
}
