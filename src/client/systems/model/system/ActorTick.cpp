#include "client/systems/model/system/ActorTick.hpp"

#include "client/systems/model/system/BoatRowingSystem.hpp"
#include "client/systems/model/system/DroppedItemSystem.hpp"
#include "client/systems/model/system/FallingSystem.hpp"
#include "client/systems/model/system/InterpolationSystem.hpp"
#include "client/systems/model/system/ProjectileSystem.hpp"
#include "client/systems/model/system/SquishSystem.hpp"
#include "client/systems/model/system/StartTickSystem.hpp"

namespace perlin::entity {
    namespace {
        constexpr System systems[]{
            system<startTick>,        system<rowBoats>,       system<squish>, system<interpolate>,
            system<moveDroppedItems>, system<flyProjectiles>, system<fall>,
        };
    }

    void tickActors(entt::registry& world) {
        for (const System system : systems) {
            system(world);
        }
    }
}
