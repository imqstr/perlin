#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace perlin::nethernet {
    namespace sctp {
        inline constexpr size_t kPacketHeader = 12;
        // The chunk header and the fixed fields of an INIT or INIT ACK.
        inline constexpr size_t kInitFields = 20;
        inline constexpr uint16_t kStateCookie = 7;
        inline constexpr uint16_t kSupportedExtensions = 0x8008;

        inline uint16_t Read16(const uint8_t* at) {
            return static_cast<uint16_t>(at[0] << 8 | at[1]);
        }
        inline size_t Padded(size_t size) {
            return (size + 3) & ~size_t{3};
        }
    }

    // Puts the parameters of an INIT or INIT ACK in the game's order: the state cookie, the forward
    // TSN support, then the extensions by number. The size of the packet stays the same.
    inline void OrderHandshake(uint8_t* packet, size_t size) {
        using namespace sctp;
        if (size < kPacketHeader + kInitFields)
            return;
        uint8_t* chunk = packet + kPacketHeader;
        const size_t length = Read16(chunk + 2);
        if ((chunk[0] != 1 && chunk[0] != 2) || length < kInitFields || Padded(length) > size - kPacketHeader)
            return;
        uint8_t* const first = chunk + kInitFields;
        uint8_t* const end = chunk + length;
        uint8_t* cookie = nullptr;
        size_t lastPadding = 0;
        for (uint8_t* at = first; end - at >= 4;) {
            const size_t parameter = Read16(at + 2);
            if (parameter < 4 || parameter > static_cast<size_t>(end - at))
                return;
            if (Read16(at) == kSupportedExtensions)
                std::sort(at + 4, at + parameter);
            if (Read16(at) == kStateCookie)
                cookie = at;
            else
                lastPadding = Padded(parameter) - parameter;
            at += std::min(Padded(parameter), static_cast<size_t>(end - at));
        }
        if (!cookie || cookie == first || cookie + Read16(cookie + 2) != end || Read16(cookie + 2) % 4 != 0)
            return;
        std::rotate(first, cookie, end);
        // The padding of the last parameter does not count.
        const size_t shorter = length - lastPadding;
        chunk[2] = static_cast<uint8_t>(shorter >> 8);
        chunk[3] = static_cast<uint8_t>(shorter);
    }
}
