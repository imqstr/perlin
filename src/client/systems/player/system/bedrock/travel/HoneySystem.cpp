#include "client/systems/player/system/bedrock/travel/HoneySystem.hpp"

#include "world/movement/Honey.hpp"

namespace perlin::movement {
    void slideOnHoney(Query<ReadWrite<physics::State>, Read<InsideBlocks>> actors) {
        for (const auto [actor, state, inside] : actors.each()) {
            if (state.inWater || inside.honey.empty()) {
                continue;
            }
            const float width = state.bodySize ? (*state.bodySize)[0] : static_cast<float>(physics::kWidth);
            physics::SetVelocity(state, physics::bds::HoneyContacts(physics::PositionOf(state),
                                                                    physics::VelocityOf(state), width,
                                                                    inside.honey, state.fallDistance));
        }
    }
}
