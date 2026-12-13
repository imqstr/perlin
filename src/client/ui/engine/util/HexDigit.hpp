#pragma once
#include "client/ui/engine/pch.hpp"

namespace perlin::ui::engine {
    inline constexpr int HexDigitLetterBase{ 10 };
    inline constexpr unsigned HexDigitRadix{ 16 };

    [[nodiscard]] constexpr int hexDigitValue(const char c) noexcept {
        if (c >= '0' && c <= '9') {
            return c - '0';
        }
        if (c >= 'a' && c <= 'f') {
            return c - 'a' + HexDigitLetterBase;
        }
        if (c >= 'A' && c <= 'F') {
            return c - 'A' + HexDigitLetterBase;
        }
        return -1;
    }
} // namespace perlin::ui::engine
