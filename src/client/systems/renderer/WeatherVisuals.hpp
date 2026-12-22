#pragma once
#include "client/systems/gfx/FrustumPlanes.hpp"
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <vector>

namespace perlin::weather_visuals {
    // A 31 by 31 window has no collisions, including across negative coordinates.
    inline constexpr int MaxRadius = 15;
    inline constexpr unsigned CacheSide = 32;
    static_assert(CacheSide > MaxRadius * 2 && !(CacheSide & (CacheSide - 1)));
    constexpr unsigned ColumnIndex(int x, int z) {
        return (static_cast<unsigned>(z) & (CacheSide - 1)) * CacheSide +
               (static_cast<unsigned>(x) & (CacheSide - 1));
    }

    // Three rows amortize plane tests without making the bounds too wide at radius five.
    inline constexpr int RowsPerGroup = 3;
    inline unsigned RowGroupMask(const float (&planes)[6][4], int cx, int cy, int cz, int radius, int dz) {
        const int lastZ = cz + std::min(radius, dz + RowsPerGroup - 1);
        return FrustumPlaneMask(planes, cx - radius - .25f, static_cast<float>(cy - radius), cz + dz - .25f,
                                cx + radius + 1.25f, static_cast<float>(cy + radius), lastZ + 1.25f);
    }

    inline constexpr int TileWidth = 64, TileHeight = 256;
    inline constexpr uint32_t ScrollTickMask = 131071u;
    inline constexpr float AlphaCutoff = 0.1f;

    // Java 26.3 clamps squared distance before interpolating to 0.5.
    inline float Opacity(bool snow, float distanceSquared, int radius, float rain) {
        const float fade =
            1.0f - std::clamp(distanceSquared / static_cast<float>(radius * radius), 0.0f, 1.0f);
        return std::clamp((0.5f + (snow ? 0.3f : 0.5f) * fade) * rain, 0.0f, 1.0f);
    }

    // Original, sparse procedural tiles for offline use when the Java assets
    // are unavailable. Never stretch a short Bedrock atlas strip into a tile.
    inline std::vector<uint8_t> FallbackTile(bool snow) {
        std::vector<uint8_t> rgba(TileWidth * TileHeight * 4, 0);
        uint32_t state = snow ? 0x29b1d4efu : 0x81a7c93bu;
        const auto random = [&]() {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        };
        for (int i = 0; i < (snow ? 116 : 34); ++i) {
            const int x = static_cast<int>(random() % TileWidth);
            const int y = static_cast<int>(random() % TileHeight);
            const int length = snow ? 1 : 7 + static_cast<int>(random() % 10);
            const int opacity = snow ? 255 : 95 + static_cast<int>(random() % 75);
            for (int n = 0; n < length; ++n) {
                const int a = snow ? opacity : opacity * std::min({n + 1, length - n, 3}) / 3;
                auto* p = &rgba[((y + n) % TileHeight * TileWidth + x) * 4];
                p[0] = snow ? 255 : 104;
                p[1] = snow ? 255 : 131;
                p[2] = snow ? 255 : 188;
                p[3] = std::max(p[3], static_cast<uint8_t>(a));
            }
        }
        return rgba;
    }
    // Java int arithmetic wraps modulo 2^32, including negative world coordinates.
    inline uint32_t ColumnSeed(int x, int z) {
        const uint32_t columnX = static_cast<uint32_t>(x), columnZ = static_cast<uint32_t>(z);
        return (columnX * columnX * 3121u + columnX * 45238971u) ^
               (columnZ * columnZ * 418711u + columnZ * 13761u);
    }
    class JavaRandom {
        static constexpr uint64_t multiplier = 0x5DEECE66Dull;
        static constexpr uint64_t increment = 0xBull;
        static constexpr int stateBits = 48;
        static constexpr uint64_t stateMask = (1ull << stateBits) - 1;

    public:
        void SetSeed(int64_t seed) {
            state = (static_cast<uint64_t>(seed) ^ multiplier) & stateMask;
            haveGaussian = false;
        }
        float NextFloat() {
            return static_cast<float>(Next(24)) / static_cast<float>(1 << 24);
        }
        double NextDouble() {
            return static_cast<double>((static_cast<int64_t>(Next(26)) << 27) + Next(27)) *
                   (1.0 / static_cast<double>(1ll << 53));
        }
        double NextGaussian() {
            if (haveGaussian) {
                haveGaussian = false;
                return nextGaussian;
            }
            double v1, v2, sq;
            do {
                v1 = 2.0 * NextDouble() - 1.0;
                v2 = 2.0 * NextDouble() - 1.0;
                sq = v1 * v1 + v2 * v2;
            } while (sq >= 1.0 || sq == 0.0);
            const double mul = std::sqrt(-2.0 * std::log(sq) / sq);
            nextGaussian = v2 * mul;
            haveGaussian = true;
            return v1 * mul;
        }

    private:
        int32_t Next(int bits) {
            state = (state * multiplier + increment) & stateMask;
            return static_cast<int32_t>(static_cast<int64_t>(state) >> (stateBits - bits));
        }
        uint64_t state = 0;
        bool haveGaussian = false;
        double nextGaussian = 0.0;
    };

    struct ColumnMotion {
        float rainSpeed = 0.0f;
        double u = 0.0, uDrift = 0.0, v = 0.0, vDrift = 0.0;
    };
    inline ColumnMotion SampleMotion(int x, int z, bool snow) {
        JavaRandom random;
        random.SetSeed(static_cast<int64_t>(static_cast<int32_t>(ColumnSeed(x, z))));
        ColumnMotion motion;
        if (snow) {
            motion.u = random.NextDouble();
            motion.uDrift = random.NextGaussian();
            motion.v = random.NextDouble();
            motion.vDrift = random.NextGaussian();
        } else {
            motion.rainSpeed = random.NextFloat();
        }
        return motion;
    }
    inline float RainScroll(int64_t tick, float partial, int x, int z, float random) {
        const uint32_t columnX = static_cast<uint32_t>(x), columnZ = static_cast<uint32_t>(z);
        const uint32_t phase =
            columnX * columnX * 3121u + columnX * 45238971u + columnZ * columnZ * 418711u + columnZ * 13761u;
        // Preserve continuous scrolling between ticks. Reducing time modulo
        // 32 *before* multiplying by the random speed causes visible jumps.
        const float time =
            static_cast<float>((static_cast<uint32_t>(tick) & ScrollTickMask) + (phase & 255u)) + partial;
        return std::fmod(-time / 32.0f * (3.0f + random), 32.0f);
    }
    // Rain density follows unmodified sky exposure, not time-of-day light or
    // block light. Covered caves should not inherit the surface rain fog.
    inline float RainFog(float rain, int skyLight, bool overworld) {
        return overworld ? std::clamp(rain, 0.0f, 1.0f) * std::clamp(skyLight, 0, 15) / 15.0f : 0.0f;
    }
}
