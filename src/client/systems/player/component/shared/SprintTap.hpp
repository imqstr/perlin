#pragma once

namespace perlin::movement {
    // The first push of a double push forward. A second one within its time starts the sprint.
    struct SprintTap {
        int ticks = 7;
    };
}
