#pragma once

namespace perlin::server::player {
    struct Health {
        float value = 20.0f;
        float absorption = 0.0f;
        int invulnerable = 0;
        float lastHurt = 0.0f;
    };
}
