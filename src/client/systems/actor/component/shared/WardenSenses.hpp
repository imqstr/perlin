#pragma once

namespace perlin::entity {
    struct WardenSenses {
        int heartbeatInterval = 0; // the next beat starts with it
        int beatLength = 0, beatTicks = 0;
        int vibrationTicks = -1; // since the last one, negative before the first
    };
}
