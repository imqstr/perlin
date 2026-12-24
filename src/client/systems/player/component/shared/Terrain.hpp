#pragma once

namespace perlin::physics {
    class World;
}

namespace perlin::movement {
    struct Terrain {
        const physics::World* blocks;
    };
}
