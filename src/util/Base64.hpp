#pragma once
#include <cstdint>
#include <string>
#include <string_view>

namespace perlin::base64 {
    // Reads the standard and the URL alphabet, and skips padding and line breaks.
    inline std::string Decode(std::string_view text) {
        std::string out;
        out.reserve(text.size() * 3 / 4);
        uint32_t bits = 0;
        int count = 0;
        for (const char c : text) {
            int value;
            if (c >= 'A' && c <= 'Z') {
                value = c - 'A';
            } else if (c >= 'a' && c <= 'z') {
                value = c - 'a' + 26;
            } else if (c >= '0' && c <= '9') {
                value = c - '0' + 52;
            } else if (c == '-' || c == '+') {
                value = 62;
            } else if (c == '_' || c == '/') {
                value = 63;
            } else {
                continue;
            }
            bits = (bits << 6) | static_cast<uint32_t>(value);
            count += 6;
            if (count >= 8) {
                count -= 8;
                out.push_back(static_cast<char>((bits >> count) & 0xFF));
            }
        }
        return out;
    }
}
