#pragma once

#include "client/ui/engine/util/LenientJson.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace perlin::ui::engine {
    [[nodiscard]] inline std::optional<float> jsonFiniteFloat(LenientValue value) {
        auto number = value.asNumber();
        if (!number || !std::isfinite(*number) || std::abs(*number) > std::numeric_limits<float>::max()) return {};
        return static_cast<float>(*number);
    }
    [[nodiscard]] inline std::optional<float> jsonNonnegativeFloat(LenientValue value) {
        const auto number = jsonFiniteFloat(value);
        if (number && *number >= 0) return number;
        return {};
    }
    [[nodiscard]] inline std::optional<std::uint32_t>
    jsonUnsigned(LenientValue value, std::uint32_t maximum = std::numeric_limits<std::uint32_t>::max()) {
        const auto num = value.asInteger();
        if (!num || *num < 0 || static_cast<std::uint64_t>(*num) > maximum) return {};
        return static_cast<std::uint32_t>(*num);
    }
} // namespace perlin::ui::engine
