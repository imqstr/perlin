#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>

namespace perlin::server::potions {
    struct Effect {
        int meta, id, amplifier, ticks;
    };
    // Shared Bedrock aux table, previously private to drinking potions.
    inline constexpr Effect kEffects[] = {
        {5, 16, 0, 3600},  {6, 16, 0, 9600},  {7, 14, 0, 3600},  {8, 14, 0, 9600},  {9, 8, 0, 3600},
        {10, 8, 0, 9600},  {11, 8, 1, 1800},  {12, 12, 0, 3600}, {13, 12, 0, 9600}, {14, 1, 0, 3600},
        {15, 1, 0, 9600},  {16, 1, 1, 1800},  {17, 2, 0, 1800},  {18, 2, 0, 4800},  {42, 2, 3, 400},
        {19, 13, 0, 3600}, {20, 13, 0, 9600}, {21, 6, 0, 1},     {22, 6, 1, 1},     {23, 7, 0, 1},
        {24, 7, 1, 1},     {25, 19, 0, 900},  {26, 19, 0, 2400}, {27, 19, 1, 432},  {28, 10, 0, 900},
        {29, 10, 0, 2400}, {30, 10, 1, 450},  {31, 5, 0, 3600},  {32, 5, 0, 9600},  {33, 5, 1, 1800},
        {34, 18, 0, 1800}, {35, 18, 0, 4800}, {36, 20, 1, 800},  {37, 2, 3, 400},   {37, 11, 2, 400},
        {38, 2, 3, 800},   {38, 11, 2, 800},  {39, 2, 5, 400},   {39, 11, 3, 400},  {40, 27, 0, 1800},
        {41, 27, 0, 4800}, {43, 32, 0, 3600}, {44, 33, 0, 3600}, {45, 34, 0, 3600}, {46, 35, 0, 3600}};
    // Bedrock arrow aux 6 is night vision, potion aux 5. Plain arrow aux 0 is not a potion.
    inline int ArrowPotion(uint16_t aux) {
        return aux >= 6 && aux <= 47 ? static_cast<int>(aux) - 1 : -1;
    }
    inline constexpr int CloudWait = 20, CloudDuration = 600, CloudReapply = 40;
    inline constexpr float CloudInitialRadius = 3.0f, CloudRadiusOnUse = -0.5f;
    inline bool Harmful(int id) {
        return id == 2 || id == 4 || id == 7 || id == 9 || id == 15 || id == 17 || id == 18 || id == 19 ||
               id == 20 || id == 25 || id == 28 || id >= 32;
    }
    inline bool Instant(const Effect& e) {
        return e.id == 6 || e.id == 7;
    }
    inline int Duration(const Effect& e, double scale) {
        if (scale <= 0.0)
            return 0;
        return Instant(e) ? 1 : std::max(0, static_cast<int>(std::floor(e.ticks * std::min(1.0, scale))));
    }
}
