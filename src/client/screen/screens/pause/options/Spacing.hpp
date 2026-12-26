#pragma once
#include <algorithm>
#include <cmath>

namespace perlin::screen::settings {
    // Distances in GUI units. They follow the room there is: `tight` in 427x240, `wide` from 960x540 on.
    struct Spacing {
        float room;
        Spacing(int w, int h) : room(std::clamp(std::min((w - 427) / 533.f, (h - 240) / 300.f), 0.f, 1.f)) {}
        int operator()(int tight, int wide) const {
            return tight + static_cast<int>(std::lround(static_cast<float>(wide - tight) * room));
        }
    };
}
