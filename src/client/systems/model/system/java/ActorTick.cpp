#include "client/systems/model/system/java/ActorTick.hpp"

#include "client/systems/model/system/java/BoatRowingSystem.hpp"
#include "client/systems/model/system/java/FallingSystem.hpp"
#include "client/systems/model/system/java/ProjectileSystem.hpp"
#include "client/systems/model/system/shared/DroppedItemSystem.hpp"
#include "client/systems/model/system/shared/InterpolationSystem.hpp"
#include "client/systems/model/system/shared/SquishSystem.hpp"
#include "client/systems/model/system/shared/StartTickSystem.hpp"

namespace perlin::entity {
    namespace {
        constexpr System release189[]{
            system<startTick>,          system<squish>,   system<interpolate>, system<moveDroppedItems>,
            system<flyJavaProjectiles>, system<fallJava>,
        };

        constexpr System withPaddles[]{
            system<startTick>,        system<rowBoats>,           system<squish>,   system<interpolate>,
            system<moveDroppedItems>, system<flyJavaProjectiles>, system<fallJava>,
        };
    }

    std::span<const System> javaActorSystems(java::Version version) {
        return version == java::Version::Release189 ? std::span<const System>(release189) : withPaddles;
    }
}
