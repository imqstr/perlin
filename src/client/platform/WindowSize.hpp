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
        const size_t x = text.find_first_of("xX");
        if (x == std::string_view::npos)
            return {};
        WindowSize size;
        const std::string_view w = text.substr(0, x);
        const std::string_view h = text.substr(x + 1);
        const auto rw = std::from_chars(w.data(), w.data() + w.size(), size.width);
        const auto rh = std::from_chars(h.data(), h.data() + h.size(), size.height);
        if (rw.ec != std::errc{} || rw.ptr != w.data() + w.size() || rh.ec != std::errc{} ||
            rh.ptr != h.data() + h.size())
            return {};
        if (size.width < kMinWindowSide || size.height < kMinWindowSide || size.width > kMaxWindowSide ||
            size.height > kMaxWindowSide)
            return {};
        return size;
    }
}
