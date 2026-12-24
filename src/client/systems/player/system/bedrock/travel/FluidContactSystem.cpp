#include "client/systems/player/system/bedrock/travel/FluidContactSystem.hpp"

#include "world/movement/FluidState.hpp"

#include <optional>

namespace perlin::movement {
    void touchFluids(Query<ReadWrite<physics::State>, Has<Travelling>> actors, Shared<Terrain> terrain) {
        namespace bds = physics::bds;
        const auto never = [] {
            return false;
        };
        for (const auto [actor, state] : actors.each()) {
            const bool low = state.collisionHeight == static_cast<float>(physics::kSneakHeight);
            const uint32_t fluid = physics::FluidAround(*terrain->blocks, physics::BoundingBox(state, low));
            std::optional<uint32_t> splash;
            bds::UpdateWaterState(fluid, state.inWater, state.fallDistance, splash, never, never);
            state.inLava = bds::WasInLava(fluid);
            bds::UpdateLavaFallDistance(fluid, state.fallDistance);
        }
    }
}
