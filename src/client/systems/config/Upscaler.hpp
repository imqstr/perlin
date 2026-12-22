#pragma once

namespace perlin::upscaler {
    // FrameParams and PostEffectInputs carry these IDs as integers.
    inline constexpr int kOff = 0;
    inline constexpr int kBicubic = 1;
    inline constexpr int kFsr1 = 2;
    inline constexpr int kTemporal = 3;
    inline constexpr int kBilinear = 4;
}
