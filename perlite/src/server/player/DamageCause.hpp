#pragma once
#include <cstdint>

namespace perlin::server {
    enum class DamageCause : uint8_t {
        Generic,
        Mob,
        Player,
        Projectile,
        Explosion,
        Fall,
        Void,
        Lava,
        Fire,
        Burning,
        Drowning,
        Starving,
        Suffocation,
        Cactus,
        Magma,
        BerryBush,
        Poison,
        Wither,
        Magic,
        FallingBlock,
        Kill
    };

}
