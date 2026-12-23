#include "client/systems/model/system/bedrock/ActorTick.hpp"

#include "client/systems/model/system/bedrock/FallingSystem.hpp"
#include "client/systems/model/system/bedrock/ProjectileSystem.hpp"
#include "client/systems/model/system/shared/DroppedItemSystem.hpp"
#include "client/systems/model/system/shared/InterpolationSystem.hpp"
#include "client/systems/model/system/shared/SquishSystem.hpp"
#include "client/systems/model/system/shared/StartTickSystem.hpp"

namespace perlin::entity {
    namespace {
        constexpr System systems[]{
            system<startTick>,
            system<squish>,
            system<interpolate>,
            system<moveDroppedItems>,
            system<flyBedrockProjectiles>,
            system<fallBedrock>,
        };
    }

    std::span<const System> bedrockActorSystems() {
        return systems;
    }
}
