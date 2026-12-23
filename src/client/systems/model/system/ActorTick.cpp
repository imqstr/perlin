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
        using System = void (*)(entt::registry&);

        constexpr System systems[]{
            startTick, rowBoats, squish, interpolate, moveDroppedItems, flyProjectiles, fall,
        };
    }

    void tickActors(entt::registry& world) {
        for (const System system : systems) {
            system(world);
        }
    }
}
