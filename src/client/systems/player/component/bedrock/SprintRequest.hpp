#pragma once

namespace perlin::movement {
    // A start that ends in the same tick is still reported to the server.
    enum class SprintRequest { Start, Stop, StartAndStop };
}
