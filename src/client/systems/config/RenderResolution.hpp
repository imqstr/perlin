#pragma once

#include "client/systems/config/Upscaler.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace perlin::resolution {
    inline constexpr int kMinimumPercent = 25;
    inline constexpr int kNativePercent = 100;
    inline constexpr float kSliderRange = static_cast<float>(kNativePercent - kMinimumPercent);

    constexpr int Clamp(int percent) {
        return std::clamp(percent, kMinimumPercent, kNativePercent);
    }

    inline int FromSlider(float fraction) {
        if (!std::isfinite(fraction))
            return kNativePercent;
        return kMinimumPercent +
               static_cast<int>(std::lround(std::clamp(fraction, 0.0f, 1.0f) * kSliderRange));
    }

    constexpr float ToSlider(int percent) {
        return static_cast<float>(Clamp(percent) - kMinimumPercent) / kSliderRange;
    }

    constexpr int FromStored(int manual, int legacy, bool upscaleEnabled) {
        if (manual >= 0)
            return Clamp(manual);
        return upscaleEnabled ? Clamp(legacy) : kNativePercent;
    }

    struct Mode {
        float scale;
        int upscaler;
        float sharpness;
    };

    inline Mode Select(int percent, bool enabled, std::string_view method, int sharpness,
                       float dynamic = 1.0f, bool exporting = false) {
        if (exporting)
            return {1.0f, upscaler::kOff, 0.0f};
        const float scale = static_cast<float>(Clamp(percent)) / 100.0f;
        int filter = upscaler::kOff;
        if (enabled && method != "off") {
            if (method == "temporal" || method == "taa")
                filter = upscaler::kTemporal;
            else if (method == "fsr1")
                filter = upscaler::kFsr1;
            else if (method == "bicubic")
                filter = upscaler::kBicubic;
            else if (method == "bilinear")
                filter = upscaler::kBilinear;
        }

        // A reduced manual resolution still needs a stretch to the output size.
        if (filter == upscaler::kOff)
            return {scale, scale < 1.0f ? upscaler::kBilinear : upscaler::kOff, 0.0f};
        return {std::min(scale, std::clamp(dynamic, 0.25f, 1.0f)), filter,
                static_cast<float>(std::clamp(sharpness, 0, 100)) / 100.0f};
    }
}
