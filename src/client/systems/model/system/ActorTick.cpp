#include "client/systems/model/system/ActorTick.hpp"

#include "client/systems/model/system/BedrockFallingSystem.hpp"
#include "client/systems/model/system/BedrockProjectileSystem.hpp"
#include "client/systems/model/system/BoatRowingSystem.hpp"
#include "client/systems/model/system/DroppedItemSystem.hpp"
#include "client/systems/model/system/InterpolationSystem.hpp"
#include "client/systems/model/system/JavaFallingSystem.hpp"
#include "client/systems/model/system/JavaProjectileSystem.hpp"
#include "client/systems/model/system/SquishSystem.hpp"
#include "client/systems/model/system/StartTickSystem.hpp"

namespace perlin::entity {
    namespace {
        constexpr System bedrock[]{
            system<startTick>,
            system<squish>,
            system<interpolate>,
            system<moveDroppedItems>,
            system<flyBedrockProjectiles>,
            system<fallBedrock>,
        };

        constexpr System java189[]{
            system<startTick>,          system<squish>,   system<interpolate>, system<moveDroppedItems>,
            system<flyJavaProjectiles>, system<fallJava>,
        };

        constexpr System javaWithPaddles[]{
            system<startTick>,        system<rowBoats>,           system<squish>,   system<interpolate>,
            system<moveDroppedItems>, system<flyJavaProjectiles>, system<fallJava>,
        };
    }

    std::span<const System> bedrockActorSystems() {
        return bedrock;
    }

    std::span<const System> javaActorSystems(java::Version version) {
        return version == java::Version::Release189 ? std::span<const System>(java189) : javaWithPaddles;
    }
}
