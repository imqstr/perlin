#pragma once
#include <optional>
#include <string_view>
namespace perlin::ui::engine {
    [[nodiscard]] inline std::optional<char32_t> takeUtf8(std::string_view& input) {
        if (input.empty()) return {};
        const auto first = static_cast<unsigned char>(input.front());
        input.remove_prefix(1);
        if (first < 0x80) return first;
        if (first < 0xc2 || first > 0xf4) return {};
        const unsigned count = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        if (input.size() < count) return {};
        char32_t code = first & (0x7fU >> (count + 1));
        for (unsigned i{}; i < count; ++i) {
            auto byte = static_cast<unsigned char>(input[i]);
            if ((byte & 0xc0) != 0x80) return {};
            code = (code << 6) | (byte & 0x3f);
        }
        input.remove_prefix(count);
        if ((count == 2 && code < 0x800) || (count == 3 && code < 0x10000) || (code >= 0xd800 && code <= 0xdfff)
            || code > 0x10ffff)
            return {};
        return code;
    }
} // namespace perlin::ui::engine
