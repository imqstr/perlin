#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/content/TextureRef.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/util/Easing.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <glm/packing.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <span>
namespace perlin::ui::engine {
    std::uint32_t uiGlyphFlags(UiSample mode, bool backendTexture, float textScale, bool italic, bool msdfShadow) {
        constexpr float Units{ 256.f };
        const float scaled = std::isfinite(textScale) ? std::clamp(textScale * Units, 1.f, 65535.f) : Units;
        return static_cast<std::uint32_t>(mode) | (backendTexture ? BackendTextureBit : 0u) | GlyphTextBit
               | (italic ? GlyphItalicBit : 0u) | ((msdfShadow && mode == UiSample::Msdf) ? GlyphShadowBit : 0u)
               | (static_cast<std::uint32_t>(std::round(scaled)) << GlyphScaleShift);
    }
    bool uiGradient(std::uint32_t flags) {
        return (flags & (SampleMask | SolidGradientBit)) == (static_cast<unsigned>(UiSample::Solid) | SolidGradientBit);
    }
    std::uint32_t uiSplashRotationBit(std::uint32_t flags) {
        return (flags & SampleMask) == static_cast<unsigned>(UiSample::Msdf) ? GlyphBitmapSmoothBit : GlyphShadowBit;
    }
    glm::vec2 rotateUiSplash(glm::vec2 p) {
        constexpr float Cos20{ .9396926208F }, Sin20{ .3420201433F };
        return { Cos20 * p.x + Sin20 * p.y, -Sin20 * p.x + Cos20 * p.y };
    }
    float uiGlyphScale(std::uint32_t flags) {
        return float(flags >> GlyphScaleShift) / 256.f;
    }
    float uiGlyphOpacity(std::uint32_t flags) {
        return 1.F - static_cast<float>((flags >> 8) & 255U) / 255.F;
    }
    void multiplyUiOpacity(UiQuad& quad, float opacity) {
        if (!std::isfinite(opacity)) opacity = 0;
        if ((quad.mFlags & (GlyphTextBit | SampleMask)) == (GlyphTextBit | static_cast<unsigned>(UiSample::Msdf))) {
            const auto value = std::clamp(opacity * uiGlyphOpacity(quad.mFlags), 0.F, 1.F);
            const auto attenuation = 255U - static_cast<unsigned>(std::round(255.F * value));
            quad.mFlags = (quad.mFlags & ~0xff00U) | (attenuation << 8);
        } else {
            auto color = glm::unpackUnorm4x8(quad.mColor);
            color.a *= opacity;
            quad.mColor = glm::packUnorm4x8(color);
            if (uiGradient(quad.mFlags)) {
                auto end = glm::unpackUnorm4x8(quad.mTexture);
                end.a *= opacity;
                quad.mTexture = glm::packUnorm4x8(end);
            }
        }
    }
    std::uint32_t uiTextureWord(content::TextureRef ref) {
        return ref.mPage | (std::uint32_t{ ref.mSlice } << 16);
    }
    std::array<UiVertex, 4> expandUiQuad(const UiQuad& quad) {
        std::array<UiVertex, 4> vertices{};
        for (unsigned i = 0; i < vertices.size(); ++i) {
            const glm::vec2 corner{ float(i & 1), float(i >> 1) };
            vertices[i] = {
                glm::vec2(quad.mRect) + corner * glm::vec2(quad.mRect.z, quad.mRect.w),
                glm::vec2(quad.mUvRect) + corner * glm::vec2(quad.mUvRect.z, quad.mUvRect.w),
                quad.mColor,
                quad.mTexture,
                quad.mClip,
                quad.mAnimation,
                quad.mFlags,
                { quad.mRect.z, quad.mRect.w, quad.mUvRect.z, quad.mUvRect.w }
            };
        }
        if (uiGradient(quad.mFlags)) {
            const unsigned axis = (quad.mFlags & SolidHorizontalBit) ? 1U : 2U;
            for (unsigned i = 0; i < vertices.size(); ++i)
                if (i & axis) vertices[i].mColor = quad.mTexture;
        }
        if (quad.mFlags & GlyphItalicBit) {
            const float shear = uiGlyphScale(quad.mFlags);
            for (unsigned i = 0; i < vertices.size(); ++i)
                vertices[i].mPosition.x += (i < 2 ? shear : -shear);
            vertices[1].mBaseExtents.x = quad.mRect.x;
            vertices[1].mBaseExtents.y = quad.mRect.y;
        }
        if (quad.mFlags & uiSplashRotationBit(quad.mFlags)) {
            const glm::vec2 extent{ quad.mRect.z, quad.mRect.w };
            const auto center = glm::vec2(quad.mRect) + .5F * extent;
            for (auto& vertex : vertices)
                vertex.mPosition = center + rotateUiSplash(vertex.mPosition - center);
            vertices[1].mBaseExtents.x = quad.mRect.x;
            vertices[1].mBaseExtents.y = quad.mRect.y;
        }
        return vertices;
    }
    UiClip intersectUiClip(UiClip left, UiClip right) {
        return {
            { std::max(left.mBounds.x, right.mBounds.x),
             std::max(left.mBounds.y, right.mBounds.y),
             std::min(left.mBounds.z, right.mBounds.z),
             std::min(left.mBounds.w, right.mBounds.w) }
        };
    }
    std::optional<float> evaluateUiCurve(UiCurve curve, float fraction) {
        if (!std::isfinite(fraction)) return {};
        const float t = std::clamp(fraction, 0.f, 1.f);
        switch (curve) {
        case UiCurve::Linear:
            return easeLinear(t);
        case UiCurve::InSine:
            return easeInSine(t);
        case UiCurve::OutSine:
            return easeOutSine(t);
        case UiCurve::InOutSine:
            return easeInOutSine(t);
        case UiCurve::InCubic:
            return easeInCubic(t);
        case UiCurve::OutCubic:
            return easeOutCubic(t);
        case UiCurve::InOutCubic:
            return easeInOutCubic(t);
        case UiCurve::InQuart:
            return easeInQuart(t);
        case UiCurve::OutQuart:
            return easeOutQuart(t);
        case UiCurve::InOutQuart:
            return easeInOutQuart(t);
        case UiCurve::InQuint:
            return easeInQuint(t);
        case UiCurve::OutQuint:
            return easeOutQuint(t);
        case UiCurve::InOutQuint:
            return easeInOutQuint(t);
        case UiCurve::InExpo:
            return easeInExpo(t);
        case UiCurve::OutExpo:
            return easeOutExpo(t);
        case UiCurve::InOutExpo:
            return easeInOutExpo(t);
        case UiCurve::InCirc:
            return easeInCirc(t);
        case UiCurve::OutCirc:
            return easeOutCirc(t);
        case UiCurve::InOutCirc:
            return easeInOutCirc(t);
        case UiCurve::InBack:
            return easeInBack(t);
        case UiCurve::OutBack:
            return easeOutBack(t);
        case UiCurve::InOutBack:
            return easeInOutBack(t);
        case UiCurve::InQuad:
            return easeInQuad(t);
        case UiCurve::OutQuad:
            return easeOutQuad(t);
        case UiCurve::InOutQuad:
            return easeInOutQuad(t);
        case UiCurve::InElastic:
            return easeInElastic(t);
        case UiCurve::OutElastic:
            return easeOutElastic(t);
        case UiCurve::InOutElastic:
            return easeInOutElastic(t);
        case UiCurve::Spring:
            return easeOutElastic(t);
        case UiCurve::InBounce:
            return easeInBounce(t);
        case UiCurve::OutBounce:
            return easeOutBounce(t);
        case UiCurve::InOutBounce:
            return easeInOutBounce(t);
        }
        return {};
    }
    bool applyUiAnimation(UiQuad& quad, UiClip& clip, const UiAnimationSlot& slot, float time, std::span<const std::byte> table) {
        for (unsigned i = 0; i < 4; ++i)
            if (!std::isfinite(slot.mFrom[i]) || !std::isfinite(slot.mTo[i])) return false;
        if (!std::isfinite(time) || !std::isfinite(slot.mStart) || !std::isfinite(slot.mDuration) || slot.mDuration < 0)
            return false;
        const float elapsed = std::max(0.f, time - slot.mStart);
        const float fraction = slot.mDuration > 0 ? std::min(elapsed / slot.mDuration, 1.f) : float(time >= slot.mStart);
        const auto t = evaluateUiCurve(slot.mCurve, fraction);
        if (!t) return false;
        const glm::vec4 value = slot.mFrom + *t * (slot.mTo - slot.mFrom);
        for (unsigned i = 0; i < 4; ++i)
            if (!std::isfinite(value[i])) return false;
        switch (slot.mKind) {
        case UiAnimKind::Wait:
            break;
        case UiAnimKind::Alpha: {
            multiplyUiOpacity(quad, value.x);
            break;
        }
        case UiAnimKind::Offset:
            quad.mRect.x += value.x;
            quad.mRect.y += value.y;
            break;
        case UiAnimKind::Size:
            quad.mRect.z = value.x;
            quad.mRect.w = value.y;
            break;
        case UiAnimKind::Color:
            quad.mColor = glm::packUnorm4x8(value);
            if (uiGradient(quad.mFlags)) quad.mTexture = quad.mColor;
            break;
        case UiAnimKind::Uv:
            quad.mUvRect.x += value.x;
            quad.mUvRect.y += value.y;
            break;
        case UiAnimKind::Clip:
            clip = intersectUiClip(clip, { value });
            break;
        case UiAnimKind::FlipBook:
        case UiAnimKind::AsepriteFlipBook: {
            constexpr unsigned MaxFrames{ 65535 };
            if (!slot.mFrames || slot.mFrames > MaxFrames || !std::isfinite(slot.mFps) || slot.mFps < 0) return false;
            const unsigned last = slot.mFrames - 1;
            const bool reverse = (slot.mFlags & ReverseBit) && last;
            const unsigned period = reverse ? 2 * last : slot.mFrames;
            const float ticks = std::floor(elapsed * slot.mFps);
            if (!std::isfinite(ticks)) return false;
            const unsigned frame = static_cast<unsigned>(
                (slot.mFlags & LoopBit) ? std::fmod(ticks, float(period)) : std::min(ticks, float(reverse ? period : last))
            );
            const unsigned index = reverse && frame > last ? period - frame : frame;
            const auto first = slot.mFlags >> FrameTableShift;
            if (first) {
                const auto offset = static_cast<std::size_t>(first - 1) + index;
                if (offset >= table.size() / sizeof(UiAnimationSlot)) return false;
                UiAnimationSlot entry{};
                std::memcpy(&entry, table.data() + offset * sizeof(entry), sizeof(entry));
                if (entry.mKind != UiAnimKind::SheetFrame) return false;
                for (unsigned i = 0; i < 4; ++i)
                    if (!std::isfinite(entry.mFrom[i])) return false;
                quad.mUvRect = entry.mFrom;
            } else {
                quad.mUvRect.x += slot.mFrom.x + float(index) * slot.mTo.x;
                quad.mUvRect.y += slot.mFrom.y + float(index) * slot.mTo.y;
            }
            break;
        }
        default:
            return false;
        }
        return true;
    }
} // namespace perlin::ui::engine
