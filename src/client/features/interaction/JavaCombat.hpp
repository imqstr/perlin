#pragma once
#include "world/movement/java/1.20.1/Physics.hpp"

namespace perlin {
    class GameSession;
    class LocalPlayer;
    namespace entity {
        struct Entity;
    }
    namespace particle {
        class ParticleSystem;
    }
}

// What an attack does on the client since attacks have a cooldown.
namespace perlin::interaction::combat {
    enum Enchantment { Sharpness = 16, Knockback = 19 };

    physics::java1201::AttackInput describe(GameSession& live, const LocalPlayer& player, bool charged);
    bool blinded(GameSession& live);
    void attack(GameSession& live, LocalPlayer& player, particle::ParticleSystem& particles,
                const entity::Entity& target, const physics::java1201::AttackInput& input, bool sharp);
}
