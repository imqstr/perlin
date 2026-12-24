#pragma once

namespace perlin::server::actor {
    struct Trident {
        int loyalty = 0, impaling = 0;
        bool returning = false, spent = false;
    };
}
