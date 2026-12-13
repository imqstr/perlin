#pragma once
#include <algorithm>
#include <cstddef>
#include <string_view>
namespace perlin::ui::engine {
    inline bool isUtf8Continuation(char c) {
        return (static_cast<unsigned char>(c) & 0xc0u) == 0x80u;
    }
    inline std::size_t utf8Characters(std::string_view text) {
        return static_cast<std::size_t>(std::ranges::count_if(text, [](char c) { return !isUtf8Continuation(c); }));
    }
    inline std::size_t previousUtf8Offset(std::string_view text, std::size_t offset) {
        offset = std::min(offset, text.size());
        if (offset) --offset;
        while (offset && isUtf8Continuation(text[offset]))
            --offset;
        return offset;
    }
    inline std::size_t nextUtf8Offset(std::string_view text, std::size_t offset) {
        if (offset >= text.size()) return text.size();
        ++offset;
        while (offset < text.size() && isUtf8Continuation(text[offset]))
            ++offset;
        return offset;
    }
} // namespace perlin::ui::engine
