#pragma once

namespace perlin {
    struct CrossbowState {
        enum class Projectile { None, Arrow, Rocket };

        int quickCharge = 0;
        Projectile projectile = Projectile::None;

        bool operator==(const CrossbowState&) const = default;
    };
}
