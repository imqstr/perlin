#pragma once
#include <charconv>
#include <string_view>

namespace perlin {
    struct WindowSize {
        int width = 0;
        int height = 0;
        bool Valid() const {
            return width > 0 && height > 0;
        }
    };

    inline constexpr int kMinWindowSide = 64;
    inline constexpr int kMaxWindowSide = 16384;

    // "1920x1080" (or "1920X1080"); each side 64..16384. Anything else is invalid.
    inline WindowSize ParseWindowSize(std::string_view text) {
        const auto separator = text.find_first_of("xX");
        if (separator == std::string_view::npos)
            return {};

        WindowSize size;
        const auto width = text.substr(0, separator);
        const auto height = text.substr(separator + 1);
        const auto widthResult = std::from_chars(width.data(), width.data() + width.size(), size.width);
        const auto heightResult = std::from_chars(height.data(), height.data() + height.size(), size.height);
        if (widthResult.ec != std::errc{} || widthResult.ptr != width.data() + width.size() ||
            heightResult.ec != std::errc{} || heightResult.ptr != height.data() + height.size())
            return {};
        if (size.width < kMinWindowSide || size.height < kMinWindowSide || size.width > kMaxWindowSide ||
            size.height > kMaxWindowSide)
            return {};
        return size;
    }
}
