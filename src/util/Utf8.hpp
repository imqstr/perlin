#pragma once
#include <cstdint>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace perlin {
    inline void AppendUtf8(std::string& out, char32_t cp) {
        if (cp < 0x80) {
            out += static_cast<char>(cp);
        } else if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            out += static_cast<char>(0xE0 | (cp >> 12));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (cp >> 18));
            out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    // Detect byte structure only. Complete overlong sequences bypass legacy conversion.
    inline bool IsValidUtf8(const std::string& text) {
        for (size_t offset = 0; offset < text.size();) {
            const auto lead = static_cast<unsigned char>(text[offset]);
            size_t continuationBytes;
            if (lead < 0x80)
                continuationBytes = 0;
            else if ((lead & 0xE0) == 0xC0)
                continuationBytes = 1;
            else if ((lead & 0xF0) == 0xE0)
                continuationBytes = 2;
            else if ((lead & 0xF8) == 0xF0)
                continuationBytes = 3;
            else
                return false;

            if (continuationBytes >= text.size() - offset)
                return false;
            for (size_t i = 1; i <= continuationBytes; ++i) {
                if ((static_cast<unsigned char>(text[offset + i]) & 0xC0) != 0x80)
                    return false;
            }
            offset += continuationBytes + 1;
        }
        return true;
    }

    inline std::string EnsureUtf8(const std::string& text) {
        if (IsValidUtf8(text))
            return text;
#ifdef _WIN32
        const int wide =
            MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
        if (wide <= 0)
            return text;
        std::wstring decoded(static_cast<size_t>(wide), L'\0');
        MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), decoded.data(), wide);
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, decoded.data(), wide, nullptr, 0, nullptr, nullptr);
        if (bytes <= 0)
            return text;
        std::string out(static_cast<size_t>(bytes), '\0');
        WideCharToMultiByte(CP_UTF8, 0, decoded.data(), wide, out.data(), bytes, nullptr, nullptr);
        return out;
#else
        std::string out;
        for (const unsigned char c : text) {
            if (c < 0x80) {
                out += static_cast<char>(c);
            } else {
                out += static_cast<char>(0xC0 | (c >> 6));
                out += static_cast<char>(0x80 | (c & 0x3F));
            }
        }
        return out;
#endif
    }
}
