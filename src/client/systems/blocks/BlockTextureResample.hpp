#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cstddef>

namespace perlin {
    inline void ResampleFrame(const unsigned char* data, int w, int h, size_t stride, int size,
                              uint8_t* out) {
        if (w == size && h == size) {
            const size_t row = static_cast<size_t>(size) * 4;
            if (stride == static_cast<size_t>(size))
                std::memcpy(out, data, row * size);
            else
                for (int y = 0; y < size; ++y)
                    std::memcpy(out + y * row, data + static_cast<size_t>(y) * stride * 4, row);
            return;
        }
        if (w <= size || h <= size) {
            const size_t bytes = static_cast<size_t>(size) * 4;
            for (int y = 0; y < size; ++y) {
                const auto sy = static_cast<size_t>(static_cast<int64_t>(y) * h / size);
                auto* dst = out + static_cast<size_t>(y) * bytes;
                if (y > 0 && sy == static_cast<size_t>(static_cast<int64_t>(y - 1) * h / size)) {
                    std::memcpy(dst, dst - bytes, bytes);
                    continue;
                }
                const auto* row = data + sy * stride * 4;
                if (w == size) {
                    std::memcpy(dst, row, bytes);
                    continue;
                }
                for (int x = 0; x < size; ++x) {
                    const auto sx = static_cast<size_t>(static_cast<int64_t>(x) * w / size);
                    std::memcpy(dst + x * 4, row + sx * 4, 4);
                }
            }
            return;
        }
        for (int y = 0; y < size; y++) {
            for (int x = 0; x < size; x++) {
                unsigned char avg[4];
                const unsigned char* src = avg;
                {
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
