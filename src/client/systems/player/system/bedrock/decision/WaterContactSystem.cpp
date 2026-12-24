#include "client/systems/player/system/bedrock/decision/WaterContactSystem.hpp"

namespace perlin::movement {
    void senseWater(Query<Read<physics::State>> actors, Shared<Terrain> terrain,
                    Change<TouchesWater> touches) {
        for (const auto [actor, state] : actors.each()) {
            const bool low = state.collisionHeight == static_cast<float>(physics::kSneakHeight);
            const auto body = physics::BoundingBox(state, low);
            touches.set(actor, physics::FluidAround(*terrain->blocks, body) == physics::kWaterMaterial);
        }
    }
}
