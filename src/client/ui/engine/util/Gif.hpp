#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace perlin::ui::engine {
    using GifPixel = std::array<std::uint8_t, 4>;
    struct GifFrame {
        std::vector<GifPixel> mPixels{};
        std::uint16_t mDelayCentiseconds{};
    };
    struct GifImage {
        std::uint16_t mWidth{};
        std::uint16_t mHeight{};
        std::optional<std::uint16_t> mRepeats{};
        std::vector<GifFrame> mFrames{};
    };
    [[nodiscard]] std::optional<GifImage> decodeGif(std::span<const std::byte> bytes);
} // namespace perlin::ui::engine
