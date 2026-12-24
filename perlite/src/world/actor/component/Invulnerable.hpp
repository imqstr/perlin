#pragma once

namespace perlin::server::actor {
    struct Invulnerable {
        int ticks = 0;
        float lastDamage = 0;
    };
}
