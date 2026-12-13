#pragma once
#include "client/ui/engine/pch.hpp"

#include <optional>

namespace perlin::ui::engine {
    inline std::filesystem::path pathFromUtf8(const std::string_view text) {
        return std::filesystem::path{
            std::u8string_view{ reinterpret_cast<const char8_t*>(text.data()), text.size() }
        };
    }

    [[nodiscard]] inline std::optional<std::filesystem::path> tryPathFromUtf8(const std::string_view text) noexcept {
        try {
            return pathFromUtf8(text);
        } catch (...) {
            return std::nullopt;
        }
    }

    inline std::string_view boundedUtf8(const std::string_view text, const std::size_t maxBytes) {
        constexpr unsigned char ContinuationMask{ 0xC0 };
        constexpr unsigned char ContinuationBits{ 0x80 };
        const auto result = text.substr(0, text.find('\0'));
        if (result.size() <= maxBytes) return result;
        auto end = maxBytes;
        while (end > 0 && (static_cast<unsigned char>(result[end]) & ContinuationMask) == ContinuationBits) --end;
        return result.substr(0, end);
    }

    inline void appendUtf8Bmp(std::string& out, const unsigned code) {
        constexpr unsigned OneByteLimit{ 0x80 };
        constexpr unsigned TwoByteLimit{ 0x800 };
        constexpr unsigned TwoByteLead{ 0xC0 };
        constexpr unsigned ThreeByteLead{ 0xE0 };
        constexpr unsigned ContinuationBits{ 0x80 };
        constexpr unsigned PayloadMask{ 0x3F };
        constexpr unsigned PayloadBits{ 6 };
        constexpr unsigned ThreeBytePayloadShift{ 2 * PayloadBits };
        if (code < OneByteLimit) {
            out += static_cast<char>(code);
        } else if (code < TwoByteLimit) {
            out += static_cast<char>(TwoByteLead | (code >> PayloadBits));
            out += static_cast<char>(ContinuationBits | (code & PayloadMask));
        } else {
            out += static_cast<char>(ThreeByteLead | (code >> ThreeBytePayloadShift));
            out += static_cast<char>(ContinuationBits | ((code >> PayloadBits) & PayloadMask));
            out += static_cast<char>(ContinuationBits | (code & PayloadMask));
        }
    }

    inline bool isValidUtf8(const std::string_view text) {
        constexpr unsigned char AsciiMax{ 0x7F };
        constexpr unsigned char ContinuationMask{ 0xC0 };
        constexpr unsigned char ContinuationBits{ 0x80 };
        constexpr unsigned char TwoByteMask{ 0xE0 };
        constexpr unsigned char TwoByteBits{ 0xC0 };
        constexpr unsigned char ThreeByteMask{ 0xF0 };
        constexpr unsigned char ThreeByteBits{ 0xE0 };
        constexpr unsigned char FourByteMask{ 0xF8 };
        constexpr unsigned char FourByteBits{ 0xF0 };
        int pending{};
        for (const char c : text) {
            const auto byte = static_cast<unsigned char>(c);
            if (pending > 0) {
                if ((byte & ContinuationMask) != ContinuationBits) return false;
                --pending;
            } else if (byte <= AsciiMax) {
                continue;
            } else if ((byte & TwoByteMask) == TwoByteBits) {
                pending = 1;
            } else if ((byte & ThreeByteMask) == ThreeByteBits) {
                pending = 2;
            } else if ((byte & FourByteMask) == FourByteBits) {
                pending = 3;
            } else {
                return false;
            }
        }
        return pending == 0;
    }
} // namespace perlin::ui::engine
