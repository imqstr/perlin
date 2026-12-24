#pragma once
#include "client/systems/player/component/bedrock/vehicle/Position.hpp"

namespace perlin::physics {
    class World;
}

namespace perlin::movement::vehicle {
    enum class Immersion { None, Surface, Submerged };
    enum class Liquids { Water, WaterAndLava };

    Immersion immersionAt(const physics::World& world, const Position& position, Liquids liquids);
    // How strongly the liquid carries, from 0 to 1.
    float liftAt(Immersion immersion, float y);
    float floatingSpeed(float lift, float wave);
}
