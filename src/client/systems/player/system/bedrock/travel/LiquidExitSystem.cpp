#include "client/systems/player/system/bedrock/travel/LiquidExitSystem.hpp"

#include "client/systems/player/system/bedrock/travel/Posture.hpp"

#include <vector>

namespace perlin::movement {
    void climbOutOfLiquid(Query<ReadWrite<physics::State>, Read<MoveSweep>, Without<FlightTravel>,
                                Maybe<Flying, ForcedSneak, LavaTravel, SneakInput, WaterTravel>>
                              actors,
                          Shared<Terrain> terrain) {
        std::vector<physics::Box> scratch;
        for (const auto [actor, state, sweep] : actors.each()) {
            if (!state.horizontalCollision || !actors.hasAny<LavaTravel, WaterTravel>(actor)) {
                continue;
            }
            const auto velocity = physics::VelocityOf(state);
            const float rise = ((sweep.start[1] - static_cast<float>(state.y)) + 0.6f) + velocity.y;
            const auto above =
                physics::BoundingBox(state, crouches(actors, actor)).Offset(velocity.x, rise, velocity.z);
            const auto& blocks = *terrain->blocks;
            if (!physics::TouchesFluid(blocks, above, physics::kWaterMaterial) &&
                !physics::TouchesFluid(blocks, above, physics::kLavaMaterial) &&
                physics::collision::NoCollision(blocks, above, scratch)) {
                state.vy = 0.3f;
            }
        }
    }
}
