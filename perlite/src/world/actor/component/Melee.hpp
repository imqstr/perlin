#pragma once

namespace perlin::server::actor {
    struct Melee {
        double reach = 1, chaseSpeed = 1;
        int cooldown = 20;
    };
}
