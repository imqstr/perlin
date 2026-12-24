#pragma once

namespace perlin::movement {
    // What the held jump key does this tick. Hold stops a swimmer at the surface.
    enum class JumpRequest { Ground, Swim, Hold, Climb, Scaffolding };
}
