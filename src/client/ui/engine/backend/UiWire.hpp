#pragma once
#include "client/ui/engine/content/TextureRef.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <span>

namespace perlin::ui::engine {
    enum class UiSample : std::uint32_t {
        Rgba,
        Bitmap,
        Msdf,
        Solid
    };
    enum class UiAnimKind : std::uint32_t {
        Wait,
        Alpha,
        Offset,
        Size,
        Color,
        Uv,
        Clip,
        FlipBook,
        AsepriteFlipBook,
        SheetFrame
    };
    enum class UiCurve : std::uint32_t {
        Linear,
        InSine,
        OutSine,
        InOutSine,
        InCubic,
        OutCubic,
        InOutCubic,
        InQuart,
        OutQuart,
        InOutQuart,
        InQuint,
        OutQuint,
        InOutQuint,
        InExpo,
        OutExpo,
        InOutExpo,
        InCirc,
        OutCirc,
        InOutCirc,
        InBack,
        OutBack,
        InOutBack,
        InBounce,
        OutBounce,
        InOutBounce,
        InQuad,
        OutQuad,
        InOutQuad,
        InElastic,
        OutElastic,
        InOutElastic,
        Spring,
    };
    constexpr std::uint32_t SampleMask{ 3 };
    constexpr std::uint32_t BackendTextureBit{ 4 };
    constexpr std::uint32_t GlyphItalicBit{ 8 };
    constexpr std::uint32_t GlyphShadowBit{ 16 };
    constexpr std::uint32_t GlyphTextBit{ 32 };
    constexpr std::uint32_t GrayscaleBit{ 64 };
    constexpr std::uint32_t GlyphBitmapSmoothBit{ 128 };
    constexpr std::uint32_t SolidGradientBit{ 128 };
    constexpr std::uint32_t SolidHorizontalBit{ 64 };
    [[nodiscard]] bool uiGradient(std::uint32_t flags);
    [[nodiscard]] std::uint32_t uiSplashRotationBit(std::uint32_t flags);
    [[nodiscard]] glm::vec2 rotateUiSplash(glm::vec2 offset);
    constexpr unsigned GlyphScaleShift{ 16 };
    [[nodiscard]] std::uint32_t uiGlyphFlags(UiSample mode, bool backendTexture, float textScale, bool italic, bool msdfShadow);
    [[nodiscard]] float uiGlyphOpacity(std::uint32_t flags);
    void multiplyUiOpacity(UiQuad& quad, float opacity);
    [[nodiscard]] float uiGlyphScale(std::uint32_t flags);
    constexpr std::uint32_t LoopBit{ 1 };
    constexpr std::uint32_t ReverseBit{ 2 };
    constexpr unsigned FrameTableShift{ 16 };
    struct UiClip {
        glm::vec4 mBounds{};
    };
    struct UiAnimationSlot {
        glm::vec4 mFrom{};
        glm::vec4 mTo{};
        float mStart{};
        float mDuration{};
        UiAnimKind mKind{};
        UiCurve mCurve{};
        float mFps{};
        std::uint32_t mFrames{};
        std::uint32_t mFlags{};
        std::uint32_t mNext{};
    };
    struct UiVertex {
        glm::vec2 mPosition{};
        glm::vec2 mUv{};
        std::uint32_t mColor{};
        std::uint32_t mTexture{};
        std::uint16_t mClip{};
        std::uint16_t mAnimation{};
        std::uint32_t mFlags{};
        glm::vec4 mBaseExtents{};
    };
    static_assert(std::endian::native == std::endian::little);
    static_assert(offsetof(UiQuad, mRect) == 0);
    static_assert(offsetof(UiQuad, mUvRect) == 16);
    static_assert(offsetof(UiQuad, mColor) == 32);
    static_assert(offsetof(UiQuad, mTexture) == 36);
    static_assert(offsetof(UiQuad, mClip) == 40);
    static_assert(offsetof(UiQuad, mAnimation) == 42);
    static_assert(offsetof(UiQuad, mFlags) == 44);
    static_assert(offsetof(UiClip, mBounds) == 0);
    static_assert(offsetof(UiAnimationSlot, mFrom) == 0);
    static_assert(offsetof(UiAnimationSlot, mTo) == 16);
    static_assert(offsetof(UiAnimationSlot, mStart) == 32);
    static_assert(offsetof(UiAnimationSlot, mDuration) == 36);
    static_assert(offsetof(UiAnimationSlot, mKind) == 40);
    static_assert(offsetof(UiAnimationSlot, mCurve) == 44);
    static_assert(offsetof(UiAnimationSlot, mFps) == 48);
    static_assert(offsetof(UiAnimationSlot, mFrames) == 52);
    static_assert(offsetof(UiAnimationSlot, mFlags) == 56);
    static_assert(offsetof(UiAnimationSlot, mNext) == 60);
    static_assert(offsetof(UiVertex, mPosition) == 0);
    static_assert(offsetof(UiVertex, mUv) == 8);
    static_assert(offsetof(UiVertex, mColor) == 16);
    static_assert(offsetof(UiVertex, mTexture) == 20);
    static_assert(offsetof(UiVertex, mClip) == 24);
    static_assert(offsetof(UiVertex, mAnimation) == 26);
    static_assert(offsetof(UiVertex, mFlags) == 28);
    static_assert(sizeof(UiClip) == 16);
    static_assert(sizeof(UiAnimationSlot) == 64);
    static_assert(offsetof(UiVertex, mBaseExtents) == 32);
    static_assert(sizeof(UiVertex) == 48);
    [[nodiscard]] std::uint32_t uiTextureWord(content::TextureRef ref);
    [[nodiscard]] std::array<UiVertex, 4> expandUiQuad(const UiQuad& quad);
    [[nodiscard]] UiClip intersectUiClip(UiClip left, UiClip right);
    [[nodiscard]] std::optional<float> evaluateUiCurve(UiCurve curve, float fraction);
    [[nodiscard]] bool
    applyUiAnimation(UiQuad& quad, UiClip& clip, const UiAnimationSlot& slot, float time, std::span<const std::byte> table = {});
} // namespace perlin::ui::engine
