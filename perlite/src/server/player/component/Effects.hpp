#pragma once
#include <map>

namespace perlin::server::player {
    namespace effect {
        enum Id : int {
            Speed = 1,
            Slowness = 2,
            Haste = 3,
            MiningFatigue = 4,
            Strength = 5,
            InstantHealth = 6,
            InstantDamage = 7,
            JumpBoost = 8,
            Nausea = 9,
            Regeneration = 10,
            Resistance = 11,
            FireResistance = 12,
            WaterBreathing = 13,
            Blindness = 15,
            Hunger = 17,
            Weakness = 18,
            Poison = 19,
            Wither = 20,
            HealthBoost = 21,
            Absorption = 22,
            Saturation = 23,
            Levitation = 24,
            FatalPoison = 25,
            ConduitPower = 26,
            SlowFalling = 27
        };
    }

    struct Effect {
        int amplifier = 0;
        int ticks = 0;
        bool particles = true;
        bool ambient = false;
    };

    struct Effects {
        std::map<int, Effect> active;

        // One more than the amplifier, 0 without the effect.
        int Level(int id) const {
            const auto it = active.find(id);
            return it == active.end() ? 0 : it->second.amplifier + 1;
        }
        float MaxHealth() const {
            return 20.0f + 4.0f * static_cast<float>(Level(effect::HealthBoost));
        }
    };
}
