#pragma once
#include "client/ui/engine/pch.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace perlin::ui::engine {
    inline constexpr std::uint64_t FnvOffsetBasis{ 0xCBF29CE484222325ULL };
    inline constexpr std::uint64_t FnvPrime{ 0x100000001B3ULL };

    [[nodiscard]] constexpr std::uint64_t fnv1Hash(const std::string_view text) {
        std::uint64_t hash{ FnvOffsetBasis };
        for (const unsigned char value : text)
            hash = (hash * FnvPrime) ^ value;
        return hash;
    }

    [[nodiscard]] constexpr std::uint64_t fnv1aHash(const std::string_view text) {
        std::uint64_t hash{ FnvOffsetBasis };
        for (const unsigned char value : text)
            hash = (hash ^ value) * FnvPrime;
        return hash;
    }

    inline constexpr std::uint32_t Fnv32OffsetBasis{ 0x811C9DC5U };
    inline constexpr std::uint32_t Fnv32Prime{ 0x01000193U };

    [[nodiscard]] constexpr std::uint32_t fnv1a32Hash(const std::string_view text) {
        std::uint32_t hash{ Fnv32OffsetBasis };
        for (const unsigned char value : text)
            hash = (hash ^ value) * Fnv32Prime;
        return hash;
    }

    inline constexpr std::uint64_t Fnv128OffsetHigh{ 0x6C62272E07BB0142ULL };
    inline constexpr std::uint64_t Fnv128OffsetLow{ 0x62B821756295C58DULL };
    inline constexpr std::uint64_t Fnv128PrimeHigh{ 0x0000000001000000ULL };
    inline constexpr std::uint64_t Fnv128PrimeLow{ 0x000000000000013BULL };
    inline constexpr int Fnv128HalfBits{ 64 };

    [[nodiscard]] constexpr std::array<std::uint64_t, 2> fnv1aHash128(const std::string_view text) {
        using Wide = unsigned __int128;
        constexpr Wide Prime{ (Wide{ Fnv128PrimeHigh } << Fnv128HalfBits) | Fnv128PrimeLow };
        Wide hash{ (Wide{ Fnv128OffsetHigh } << Fnv128HalfBits) | Fnv128OffsetLow };
        for (const unsigned char value : text)
            hash = (hash ^ value) * Prime;
        return { static_cast<std::uint64_t>(hash >> Fnv128HalfBits), static_cast<std::uint64_t>(hash) };
    }
} // namespace perlin::ui::engine
