#pragma once

namespace perlin {
    // Reads the bundled block states, versions and hardness table. Only the first call does.
    void LoadBlockData();
}
