#pragma once

#include "client/systems/resources/TextureLoader.hpp"

#include <algorithm>

namespace perlin::ui {
    // The crosshair in the corner of Bedrock's icon sheet, empty when the sheet is too small.
    inline Texture BedrockCursorFromIcons(const Texture& icons) {
        constexpr int kCursorPixels = 16;
        const int size = icons.width / kCursorPixels;
        Texture cursor;
        if (icons.width < kCursorPixels || size > icons.height ||
            icons.pixels.size() < size_t(icons.width) * icons.height * 4) {
            return cursor;
        }
        cursor.width = cursor.height = size;
        cursor.pixels.resize(size_t(size) * size * 4);
        for (int y = 0; y < size; ++y) {
            std::copy_n(icons.pixels.data() + size_t(y) * icons.width * 4, size * 4,
                        cursor.pixels.data() + size_t(y) * size * 4);
        }
        return cursor;
    }
}
