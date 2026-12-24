#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace perlin::ui::draw {
    // The bitmap atlas is mostly zero-filled until glyphs are requested.
    // Accept both in-place pixels and a separate tightly packed destination.
    inline void PremultiplyRgba(uint8_t* dst, const uint8_t* src, size_t pixels) {
        constexpr uint8_t blank[64] = {};
        while (pixels) {
            if (pixels >= 16 && std::memcmp(src, blank, sizeof(blank)) == 0) {
                if (src != dst)
                    std::memset(dst, 0, sizeof(blank));
                src += 64;
                dst += 64;
                pixels -= 16;
                continue;
            }
            const size_t count = pixels < 16 ? pixels : 16;
            for (size_t i = 0; i < count; ++i) {
                const unsigned a = src[3];
                if (a != 255 || dst != src) {
                    dst[0] = static_cast<uint8_t>((src[0] * a + 127) / 255);
                    dst[1] = static_cast<uint8_t>((src[1] * a + 127) / 255);
                    dst[2] = static_cast<uint8_t>((src[2] * a + 127) / 255);
                    dst[3] = static_cast<uint8_t>(a);
                }
                src += 4;
                dst += 4;
            }
            pixels -= count;
        }
    }

    // Calls upload(first row, rows) for each band of the region with pixels in it.
    template <class Upload>
    void ForEachInkBand(const uint8_t* region, size_t stride, size_t rowBytes, int height, Upload&& upload) {
        constexpr int step = 16;
        const auto blank = [&](int row) {
            const uint8_t* pixels = region + static_cast<size_t>(row) * stride;
            return pixels[0] == 0 && std::memcmp(pixels, pixels + 1, rowBytes - 1) == 0;
        };
        int first = -1;
        for (int row = 0; row < height; row += step) {
            const int end = row + step < height ? row + step : height;
            int inked = row;
            while (inked < end && blank(inked))
                ++inked;
            if (inked < end) {
                if (first < 0)
                    first = row;
            } else if (first >= 0) {
                upload(first, row - first);
                first = -1;
            }
        }
        if (first >= 0)
            upload(first, height - first);
    }
}
