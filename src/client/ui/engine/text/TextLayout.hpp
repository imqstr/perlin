#pragma once
#include "client/ui/engine/content/UiContent.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "client/ui/engine/util/UniqueFunction.hpp"

namespace perlin::ui::engine::text {
    struct TextGlyph {
        UiQuad mQuad{};
        std::uint32_t mVariantSet{};
    };
    struct GlyphVariant {
        glm::vec4 mRectDelta{};
        glm::vec4 mUv{};
        std::uint32_t mTexture{};
    };
    struct InsertionStop {
        std::size_t mByte{};
        float mX{};
    };
    struct EditLine {
        float mY{};
        float mHeight{};
        std::vector<InsertionStop> mStops{};
    };
    struct QueuedText {
        FontId mFont{};
        unsigned mVariant{};
        bool mAnimated{};
    };
    struct TextLayout {
        FontId mFont{};
        std::vector<EditLine> mEditLines{};
        std::vector<std::array<GlyphVariant, 10>> mVariants{};
        std::vector<TextGlyph> mGlyphs{};
        glm::vec2 mSize{};
        std::vector<float> mLineWidths{};
        bool mUsingEllipses{};
        bool mAnimated{};
    };
    struct TextOptions {
        FontId mBackup{};
        float mMaxHeight{};
        bool mHideHyphen{};
        bool mEditing{};
        bool mLocalize{ true };
        bool mShowSymbol{};
        bool mIgnoreColors{};
        bool mEnableProfanityFilter{};
        std::vector<std::string> mArguments{};
        auto operator<=>(const TextOptions&) const = default;
    };
    using TextMatchFilter = UniqueFunction<void(std::string_view, std::span<std::uint8_t>)>;
    struct ObfuscationClock {
        std::uint32_t mStream{};
        std::uint32_t mRoll{};
        unsigned mVariant{};
        double mRemainder{};
        bool advance(float delta, float interval);
    };
    struct FontAccess {
        static unsigned queue(FontSystem& fonts, FontId id, float delta, float interval);
        static void
        emitVariant(const TextLayout& layout, glm::vec2 origin, std::uint16_t clip, std::vector<UiQuad>& out, unsigned variant);
        static void filter(FontSystem& system, bool playerEnabled, bool localEnabled, bool textContext, TextMatchFilter matcher);
        static std::optional<std::uint32_t> texturePage(const FontSystem& system, std::uint32_t backendWord);
        static std::string translated(const FontSystem& fonts, std::string_view key, std::string argument);
        static FontId font(FontSystem& system, std::string_view name);
        static float size(std::string_view name);
        static void language(FontSystem& system, std::string_view locale, std::shared_ptr<const content::StringTable> strings);
        static void options(FontSystem& system, TextOptions options);
        static void switches(FontSystem& system, const UiBehaviourSwitches& switches);
        static bool update(FontSystem& system, double time, float guiScale);
        static std::uint64_t generation(const FontSystem& system);
    };
} // namespace perlin::ui::engine::text
