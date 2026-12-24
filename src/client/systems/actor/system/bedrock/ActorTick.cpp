#include "client/systems/actor/system/bedrock/ActorTick.hpp"

#include "client/systems/actor/system/bedrock/EmoteSystem.hpp"
#include "client/systems/actor/system/bedrock/FallingSystem.hpp"
#include "client/systems/actor/system/bedrock/ProjectileSystem.hpp"
#include "client/systems/actor/system/shared/DroppedItemSystem.hpp"
#include "client/systems/actor/system/shared/InterpolationSystem.hpp"
#include "client/systems/actor/system/shared/SquishSystem.hpp"
#include "client/systems/actor/system/shared/StartTickSystem.hpp"

namespace perlin::entity {
    namespace {
        constexpr System systems[]{
            system<startTick>,        system<squish>,
            system<interpolate>,      system<stopEmotesOnMovement>,
            system<moveDroppedItems>, system<flyBedrockProjectiles>,
            system<fallBedrock>,
        };
    }

    std::span<const System> bedrockActorSystems() {
        return systems;
    }
}
