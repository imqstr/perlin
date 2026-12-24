#pragma once

namespace perlin::server::player {
    // Thrown up by wind: only what is fallen below the height of the launch counts.
    struct WindLaunch {
        double y = 0.0;
    };
}
