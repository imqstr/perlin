#include "client/ui/engine/content/FontTables.hpp"
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/content/UiContent.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <utility>

namespace perlin::ui::engine::content::detail {
    std::optional<BitmapPage> scanBitmap(const BitmapInput& image, FontPageKey key, std::optional<unsigned> unicodePage) {
        constexpr std::uint32_t Grid{ 16 }, Channels{ 4 }, AlphaChannel{ 3 }, MaxDimension{ 4096 };
        constexpr float LayoutSize{ 8.F }, SpaceAdvance{ 4.F };
        if (image.mWidth == 0 || image.mHeight == 0 || image.mWidth > MaxDimension || image.mHeight > MaxDimension
            || image.mWidth % Grid || image.mHeight % Grid
            || image.mRgba.size() != std::size_t{ image.mWidth } * image.mHeight * Channels)
            return {};
        BitmapPage out{};
        out.mKey = std::move(key);
        out.mCellWidth = image.mWidth / Grid;
        out.mCellHeight = image.mHeight / Grid;
        constexpr unsigned IconFirst{ 0xE0 }, IconLast{ 0xF8 }, Space{ 0x20 }, Nbsp{ 0xA0 };
        const auto scale = unicodePage && *unicodePage >= IconFirst && *unicodePage <= IconLast
                               ? 1.F
                               : LayoutSize / static_cast<float>(out.mCellWidth);
        for (std::uint32_t cell{}; cell < FontPageCells; ++cell) {
            const auto xBase = (cell % Grid) * out.mCellWidth, yBase = (cell / Grid) * out.mCellHeight;
            auto left = out.mCellWidth;
            std::uint32_t right{};
            for (std::uint32_t y{}; y < out.mCellHeight; ++y) {
                const auto row = (std::size_t{ yBase + y } * image.mWidth + xBase) * Channels;
                for (std::uint32_t x{}; x < out.mCellWidth; ++x) {
                    if (image.mRgba[row + x * Channels + AlphaChannel] != std::byte{}) {
                        left = std::min(left, x);
                        right = std::max(right, x);
                    }
                }
            }
            out.mOccupied.set(cell, left != out.mCellWidth);
            if (!unicodePage) {
                out.mAdvances[cell] =
                    cell == Space ? SpaceAdvance : (left == out.mCellWidth ? 1.F : scale * static_cast<float>(right + 1) + 1.F);
            } else if (left == out.mCellWidth || (*unicodePage == 0 && (cell == 0 || cell == Space || cell == Nbsp))) {
                out.mAdvances[cell] = SpaceAdvance;
            } else {
                out.mAdvances[cell] = scale * static_cast<float>(right - left + 1) + 1.F;
                out.mOffsets[cell] = (1.F - static_cast<float>(left)) * scale;
            }
        }
        return out;
    }
    bool readSmoothAdvances(std::span<const std::byte> bytes, SmoothPage& page) {
        constexpr std::size_t WordBytes{ 4 };
        constexpr float LayoutSize{ 8.F };
        static_assert(sizeof(float) == WordBytes && std::numeric_limits<float>::is_iec559);
        if (bytes.size() != (FontPageCells + 1) * WordBytes) return false;
        if (std::ranges::any_of(bytes.first(WordBytes), [](auto b) { return b != std::byte{}; })) return false;
        for (std::size_t i{}; i < FontPageCells; ++i) {
            auto word = bytes.subspan((i + 1) * WordBytes, WordBytes);
            std::uint32_t value{};
            for (std::size_t j{}; j < word.size(); ++j)
                value |= std::to_integer<std::uint32_t>(word[j]) << (j * 8);
            const auto metric = std::bit_cast<float>(value);
            if (!std::isfinite(metric) || std::abs(metric) > std::numeric_limits<float>::max() / LayoutSize) return false;
            page.mAdvances[i] = metric * LayoutSize;
        }
        return true;
    }
    bool readGlyphRemap(std::span<const std::byte> bytes, GlyphRemap& remap) {
        if (bytes.size() % RemapRecordBytes || bytes.size() / RemapRecordBytes > MaxRemapRecords) return false;
        const auto word = [&](auto offset) {
            return static_cast<char32_t>(
                std::to_integer<unsigned>(bytes[offset]) | (std::to_integer<unsigned>(bytes[offset + 1]) << 8)
            );
        };
        for (std::size_t i{}; i < bytes.size(); i += RemapRecordBytes)
            remap.mGlyphs.insert_or_assign(word(i), word(i + 2));
        return true;
    }
} // namespace perlin::ui::engine::content::detail
