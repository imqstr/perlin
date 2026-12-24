#include "client/systems/blocks/BlockTextureResample.hpp"
#include <gtest/gtest.h>
#include <vector>
#include <array>
#include <chrono>
#include <algorithm>
#include <random>
namespace {
    void Reference(const unsigned char* data, int w, int h, size_t stride, int size, uint8_t* out) {
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                unsigned char avg[4];
                const unsigned char* src = avg;
                if (w <= size || h <= size) {
                    const int sx = std::min(w - 1, static_cast<int>((int64_t)x * w / size));
                    const int sy = std::min(h - 1, static_cast<int>((int64_t)y * h / size));
                    src = data + (static_cast<size_t>(sy) * stride + sx) * 4;
                } else {
                    const int x0 = static_cast<int>((int64_t)x * w / size),
                              x1 = std::max(x0 + 1, static_cast<int>((int64_t)(x + 1) * w / size));
                    const int y0 = static_cast<int>((int64_t)y * h / size),
                              y1 = std::max(y0 + 1, static_cast<int>((int64_t)(y + 1) * h / size));
                    double r = 0, g = 0, b = 0, a = 0;
                    int n = 0;
                    for (int yy = y0; yy < y1 && yy < h; yy++)
                        for (int xx = x0; xx < x1 && xx < w; xx++) {
                            const unsigned char* p = data + (static_cast<size_t>(yy) * stride + xx) * 4;
                            r += p[0] * p[3];
                            g += p[1] * p[3];
                            b += p[2] * p[3];
                            a += p[3];
                            n++;
                        }
                    if (a > 0) {
                        avg[0] = static_cast<unsigned char>(r / a + 0.5);
                        avg[1] = static_cast<unsigned char>(g / a + 0.5);
                        avg[2] = static_cast<unsigned char>(b / a + 0.5);
                    } else {
                        avg[0] = avg[1] = avg[2] = 0;
                    }
                    avg[3] = n ? static_cast<unsigned char>(a / n + 0.5) : 0;
                }
                uint8_t* d = out + (static_cast<size_t>(y) * size + x) * 4;
                d[0] = src[0];
                d[1] = src[1];
                d[2] = src[2];
                d[3] = src[3];
            }
        }
    }
}
TEST(BlockTextureResample, MatchesTheReference) {
    std::mt19937 rng(42);
    int cases = 0;
    for (int w : {1, 7, 16, 32, 64})
        for (int h : {1, 9, 16, 32, 64})
            for (int size : {4, 16, 32})
                for (int pad : {0, 5}) {
                    const int stride = w + pad;
                    std::vector<unsigned char> src(static_cast<size_t>(stride) * h * 4);
                    for (auto& p : src)
                        p = static_cast<unsigned char>(rng());
                    std::vector<unsigned char> a(size * size * 4), b(a.size());
                    Reference(src.data(), w, h, stride, size, a.data());
                    perlin::ResampleFrame(src.data(), w, h, stride, size, b.data());
                    ASSERT_EQ(a, b);
                    ++cases;
                }
}
