#pragma once

namespace perlin::server::actor {
    struct Beam {
        int x = 0, y = 0, z = 0;
        bool operator==(const Beam&) const = default;
    };
}
