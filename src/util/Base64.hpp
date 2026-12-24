#pragma once
#include <openssl/evp.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace perlin {

    inline std::string B64Standard(const uint8_t* data, size_t len) {
        if (len == 0)
            return {};
        // The encoder ends its text with a zero byte.
        std::string out(4 * ((len + 2) / 3) + 1, '\0');
        const int n =
            EVP_EncodeBlock(reinterpret_cast<unsigned char*>(out.data()), data, static_cast<int>(len));
        out.resize(n < 0 ? 0 : static_cast<size_t>(n));
        return out;
    }
    inline std::string B64Standard(std::string_view s) {
        return B64Standard(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    }

    // The alphabet for tokens and URLs, without padding.
    inline std::string B64Url(const uint8_t* data, size_t len) {
        std::string s = B64Standard(data, len);
        for (char& c : s) {
            c = c == '+' ? '-' : c == '/' ? '_' : c;
        }
        while (!s.empty() && s.back() == '=')
            s.pop_back();
        return s;
    }
    inline std::string B64Url(std::string_view s) {
        return B64Url(reinterpret_cast<const uint8_t*>(s.data()), s.size());
    }

    // Reads both alphabets, with or without padding.
    inline std::string B64UrlDecode(std::string_view in) {
        while (!in.empty() && in.back() == '=')
            in.remove_suffix(1);
        const size_t padding = (4 - in.size() % 4) % 4;
        std::string s(in);
        for (char& c : s) {
            c = c == '-' ? '+' : c == '_' ? '/' : c;
        }
        s.append(padding, '=');
        std::string out(s.size() / 4 * 3, '\0');
        const int n =
            EVP_DecodeBlock(reinterpret_cast<unsigned char*>(out.data()),
                            reinterpret_cast<const unsigned char*>(s.data()), static_cast<int>(s.size()));
        if (n < static_cast<int>(padding))
            return {};
        out.resize(static_cast<size_t>(n) - padding);
        return out;
    }
}
