#pragma once
#include "client/ui/engine/content/UiAssetTypes.hpp"
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/util/LenientJson.hpp"

#include <cstddef>
#include <optional>
#include <span>

namespace perlin::ui::engine::content::detail {
    bool readFontMetadata(LenientValue root, FontData& data);
    bool readEmoticons(LenientValue root, FontData& data);
    std::optional<BitmapPage> scanBitmap(const BitmapInput& image, FontPageKey key, std::optional<unsigned> unicodePage);
    bool readSmoothAdvances(std::span<const std::byte> bytes, SmoothPage& page);
    inline constexpr std::size_t RemapRecordBytes{ 4 }, MaxRemapRecords{ 65536 };
    bool readGlyphRemap(std::span<const std::byte> bytes, GlyphRemap& remap);
} // namespace perlin::ui::engine::content::detail
