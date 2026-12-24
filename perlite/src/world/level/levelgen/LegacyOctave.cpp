#include "world/level/levelgen/LegacyOctave.hpp"

#include "world/level/levelgen/bedrock/OverworldNoise.hpp"

#include <cmath>
#include <utility>

namespace perlin::server {
    LegacyOctave::LegacyOctave(bedrock::MersenneTwister& random) {
        for (float& o : origin)
            o = random.NextFloat() * 256.0f;
        for (int i = 0; i < 256; ++i)
            perm[i] = i;
        for (int i = 0; i < 256; ++i)
            std::swap(perm[i], perm[i + random.NextInt(256 - i)]);
        for (int i = 0; i < 256; ++i)
            perm[i + 256] = perm[i];
    }

    float LegacyOctave::Sample(float x, float y, float z) const {
        x += origin[0];
        y += origin[1];
        z += origin[2];
        const float fx = std::floor(x), fy = std::floor(y), fz = std::floor(z);
        const int xi = static_cast<int>(std::fmod(fx, 256.0f)) & 255;
        const int yi = static_cast<int>(std::fmod(fy, 256.0f)) & 255;
        const int zi = static_cast<int>(std::fmod(fz, 256.0f)) & 255;
        x -= fx;
        y -= fy;
        z -= fz;
        const int a = perm[xi] + yi, b = perm[xi + 1] + yi;
        auto g = [&](int xo, int yo, int zo) {
            return bedrock::Gradient(perm[perm[(xo ? b : a) + yo] + zi + zo], x - xo, y - yo, z - zo);
        };
        const float u = bedrock::Fade(x), v = bedrock::Fade(y), w = bedrock::Fade(z);
        auto plane = [&](int zo) {
            return bedrock::Lerp(v, bedrock::Lerp(u, g(0, 0, zo), g(1, 0, zo)),
                                 bedrock::Lerp(u, g(0, 1, zo), g(1, 1, zo)));
        };
        return bedrock::Lerp(w, plane(0), plane(1));
    }

    void LegacyOctave::Add(std::span<float> out, int width, int height, int cx, int cz, float horizontal,
                           float vertical, float frequency) const {
        const float xs = horizontal * frequency, ys = vertical * frequency;
        // Retain the old improved-noise column cache: the four X/Z gradients are
        // recomputed when entering a new permutation cell in Y, and otherwise reused.
        size_t index = 0;
        for (int x = 0; x < width; ++x)
            for (int z = 0; z < width; ++z) {
                const float px =
                    static_cast<float>(static_cast<int64_t>(cx) * (width - 1) + x) * xs + origin[0];
                const float pz =
                    static_cast<float>(static_cast<int64_t>(cz) * (width - 1) + z) * xs + origin[2];
                // Reduce the integer part in floating point to avoid an overflowing int conversion
                // in distant chunks. The permutation itself is periodic with period 256.
                const float fx0 = std::floor(px), fz0 = std::floor(pz);
                const int ix = static_cast<int>(std::fmod(fx0, 256.0f)) & 255;
                const int iz = static_cast<int>(std::fmod(fz0, 256.0f)) & 255;
                const float fx = px - fx0, fz = pz - fz0;
                const float u = bedrock::Fade(fx), w = bedrock::Fade(fz);
                int previous = -1;
                std::array<float, 4> cached{};
                for (int y = 0; y < height; ++y) {
                    const float py = static_cast<float>(y) * ys + origin[1];
                    const float floorY = std::floor(py), fy = py - floorY;
                    const int iy = static_cast<int>(floorY) & 255;
                    // The legacy dimension sampler uses the full fractional Y
                    // coordinate when evaluating the cached gradients. Reducing it
                    // modulo the octave step distorts low-frequency terrain.
                    const float gy = fy;
                    if (y == 0 || iy != previous) {
                        const int a = perm[ix] + iy, b = perm[ix + 1] + iy;
                        auto gradient = [&](int xo, int yo, int zo) {
                            const int h = perm[perm[(xo ? b : a) + yo] + iz + zo];
                            return bedrock::Gradient(h, fx - xo, gy - yo, fz - zo);
                        };
                        for (int zo = 0; zo < 2; ++zo)
                            for (int yo = 0; yo < 2; ++yo)
                                cached[zo * 2 + yo] =
                                    bedrock::Lerp(u, gradient(0, yo, zo), gradient(1, yo, zo));
                        previous = iy;
                    }
                    const float v = bedrock::Fade(fy);
                    out[index++] += bedrock::Lerp(w, bedrock::Lerp(v, cached[0], cached[1]),
                                                  bedrock::Lerp(v, cached[2], cached[3])) /
                                    frequency;
                }
            }
    }
}
