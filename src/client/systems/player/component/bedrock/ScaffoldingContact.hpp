#pragma once

namespace perlin::movement {
    struct ScaffoldingContact {
        bool inside = false, over = false;
        bool ascendable = false, descendable = false;
        // The player sneaks down through it.
        bool descending = false;
    };
}
