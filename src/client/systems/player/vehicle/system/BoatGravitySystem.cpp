#include "client/systems/player/vehicle/system/BoatGravitySystem.hpp"

namespace perlin::movement::vehicle {
    void pullBoatsDown(Query<ReadWrite<Velocity>, Has<Boat>> boats) {
        for (const auto [boat, velocity] : boats.each()) {
            velocity.y = (velocity.y + -0.04f) * 0.98f;
        }
    }
}
