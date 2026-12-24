#include "client/systems/player/system/bedrock/vehicle/BoatGravitySystem.hpp"

namespace perlin::movement::vehicle {
    void pullBoatsDown(Query<ReadWrite<Velocity>, Has<Boat>> boats) {
        for (const auto [boat, velocity] : boats.each()) {
            velocity.y = (velocity.y + -0.04f) * 0.98f;
        }
    }
}
