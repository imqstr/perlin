#pragma once
#include "client/ui/engine/text/FontFaces.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <cstdint>
#include <glm/vec4.hpp>
#include <map>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
namespace perlin::ui::engine::text {
    using GlyphKey = std::tuple<FontId, FontId, char32_t, bool, float>;
    using GlyphCache = std::map<GlyphKey, FaceGlyph>;
    struct MeasureContext {
        FontFaces& mFaces;
        GlyphCache& mGlyphs;
        const TextStyle& mStyle;
        const TextOptions& mOptions;
        std::string_view mFace{};
        std::string_view mBackup{};
        float mGuiScale{ 1 };
        bool mWide{};
        std::map<std::tuple<std::uint32_t, bool, float, float>, std::vector<FaceGlyph>> mCandidates{};
        FontCode remap(char32_t source) const;
        FaceGlyph resolve(FontCode code);
    };
    TextLayout measureText(MeasureContext& ctx, std::string_view text);
} // namespace perlin::ui::engine::text
