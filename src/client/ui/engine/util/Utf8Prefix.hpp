#pragma once
#include <cstddef>
#include <string_view>

namespace perlin::ui::engine {
    [[nodiscard]] inline std::size_t utf8PrefixLength(std::string_view text, std::size_t maxBytes, std::size_t maxCharacters) {
        constexpr unsigned char ContinuationMask{ 0xC0 };
        constexpr unsigned char ContinuationBits{ 0x80 };
        std::size_t end{};
        for (std::size_t count{}; count < maxCharacters && end < text.size() && end < maxBytes; ++count) {
            auto next = end + 1;
            while (next < text.size() && (static_cast<unsigned char>(text[next]) & ContinuationMask) == ContinuationBits)
                ++next;
            if (next > maxBytes) break;
            end = next;
        }
        return end;
    }
} // namespace perlin::ui::engine
