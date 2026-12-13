#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/backend/UiWire.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::draw {
    GeometryContext::GeometryContext(
        UiServices& services, text::FontSystem& fonts, UiBehaviourSwitches switches, std::size_t limit
    )
        : mServices(services), mFonts(fonts), mSwitches(switches), mLimit(limit) {
    }
    void GeometryContext::clear() {
        this->mPieces.clear();
        this->mPasses.clear();
        this->mMaterial = {};
        this->mAnimated = false;
        this->mItemCount = 0;
        this->mRetryCapacity = 0;
    }
    bool GeometryContext::hasRoom() {
        if (this->mPieces.size() < this->mLimit) return true;
        this->mRetryCapacity = this->mLimit + 1;
        return false;
    }
    void GeometryContext::drawImage(UiTextureHandle texture, const UiRect& rect, glm::vec4 uv, std::uint32_t color) {
        if (!(rect.mSize.x > 0 && rect.mSize.y > 0) || !this->hasRoom()) return;
        this->mPieces.push_back(
            {
                { { rect.mOrigin, rect.mSize }, uv, color, uiTextureWord(texture) },
                this->mMaterial, texture.mPage
        }
        );
    }
    void
    GeometryContext::backendImage(UiTextureId array, std::uint32_t slice, const UiRect& rect, glm::vec4 uv, std::uint32_t color) {
        const auto base = static_cast<std::uint32_t>(array);
        if (!base || slice > std::numeric_limits<std::uint32_t>::max() - base || !(rect.mSize.x > 0 && rect.mSize.y > 0)
            || !this->hasRoom())
            return;
        this->mPieces.push_back(
            {
                { { rect.mOrigin, rect.mSize }, uv, color, base + slice, 0, 0, BackendTextureBit },
                this->mMaterial, base
        }
        );
    }
    void GeometryContext::gradient(const UiRect& rect, std::uint32_t first, std::uint32_t last, bool horizontal) {
        const auto start = this->mPieces.size();
        this->drawRect(rect, first);
        if (this->mPieces.size() == start) return;
        auto& q = this->mPieces.back().mQuad;
        q.mFlags |= SolidGradientBit | (horizontal ? SolidHorizontalBit : 0U);
        q.mTexture = last;
    }
    void GeometryContext::splashGlyphs(const text::TextLayout& layout, glm::vec2 anchor, float scale) {
        const auto start = this->mPieces.size();
        this->glyphs(layout, {});
        for (std::size_t i = start; i < this->mPieces.size(); ++i) {
            auto& q = this->mPieces[i].mQuad;
            const glm::vec2 extent{ q.mRect.z, q.mRect.w };
            const auto offset = (glm::vec2(q.mRect) + .5F * (extent - layout.mSize)) * scale;
            const auto scaled = extent * scale;
            q.mRect = { anchor + rotateUiSplash(offset) - .5F * scaled, scaled };
            if (q.mFlags & GlyphTextBit) {
                const auto encoded = std::clamp(std::round(uiGlyphScale(q.mFlags) * scale * 256.F), 1.F, 65535.F);
                q.mFlags = (q.mFlags & 0xffffU) | (static_cast<std::uint32_t>(encoded) << GlyphScaleShift);
            }
            q.mFlags |= uiSplashRotationBit(q.mFlags);
        }
    }
    void GeometryContext::drawRect(const UiRect& rect, std::uint32_t color) {
        const auto count = this->mPieces.size();
        this->drawImage({}, rect, { 0, 0, 1, 1 }, color);
        if (count != this->mPieces.size()) this->mPieces.back().mQuad.mFlags = static_cast<std::uint32_t>(UiSample::Solid);
    }
    void
    GeometryContext::drawNineSlice(UiTextureHandle texture, const UiRect& rect, const NineSlice& slice, std::uint32_t color) {
        this->imageSlices(texture, rect, { 0, 0, 1, 1 }, slice, color);
    }
    void GeometryContext::imageSlices(
        UiTextureHandle texture, const UiRect& rect, glm::vec4 uv, const NineSlice& slice, std::uint32_t color
    ) {
        auto m = slice.marginsLeftTopRightBottom();
        auto axis = [](float extent, float a, float b) {
            extent = std::max(0.f, extent);
            a = std::max(0.f, a);
            b = std::max(0.f, b);
            const float scale = a + b > extent ? extent / (a + b) : 1.f;
            return std::array<float, 4>{ 0, a * scale, extent - b * scale, extent };
        };
        if (!(slice.mBaseSize.x > 0 && slice.mBaseSize.y > 0)) return;
        auto x = axis(rect.mSize.x, m.x, m.z), y = axis(rect.mSize.y, m.y, m.w);
        auto u = axis(slice.mBaseSize.x, m.x, m.z), v = axis(slice.mBaseSize.y, m.y, m.w);
        for (std::size_t j{}; j < 3; ++j)
            for (std::size_t i{}; i < 3; ++i) {
                const glm::vec2 pos{ x[i], y[j] }, size{ x[i + 1] - x[i], y[j + 1] - y[j] };
                const glm::vec2 tex{ uv.z, uv.w };
                this->drawImage(
                    texture,
                    { rect.mOrigin + pos, size },
                    { glm::vec2(uv) + tex * glm::vec2(u[i], v[j]) / slice.mBaseSize,
                      tex * glm::vec2(u[i + 1] - u[i], v[j + 1] - v[j]) / slice.mBaseSize },
                    color
                );
            }
    }
    void GeometryContext::drawText(std::string_view text, glm::vec2 origin, const text::TextStyle& style) {
        text::FontAccess::options(this->mFonts, {});
        this->glyphs(this->mFonts.layout(text, style), origin);
    }
    void GeometryContext::glyphs(const text::TextLayout& layout, glm::vec2 origin) {
        this->mAnimated |= layout.mAnimated;
        std::vector<UiQuad> quads;
        const auto ordinal = this->mItemCount++;
        const auto variant =
            this->mReplay && this->mItems && ordinal < this->mItems->size()
                ? (*this->mItems)[ordinal].mVariant
                : text::FontAccess::queue(this->mFonts, layout.mFont, this->mFrameDelta, this->mSwitches.mObfuscationInterval);
        if (this->mItems && ordinal < MaxScreenQuads) {
            if (this->mItems->size() == ordinal) this->mItems->emplace_back();
            (*this->mItems)[ordinal] = { layout.mFont, variant, layout.mAnimated };
        }
        text::FontAccess::emitVariant(layout, origin, 0, quads, variant);
        for (const auto& q : quads) {
            if (!this->hasRoom()) break;
            auto page = q.mTexture & 0xffffU;
            if (q.mFlags & BackendTextureBit) {
                auto base = text::FontAccess::texturePage(this->mFonts, q.mTexture);
                if (!base) continue;
                page = *base;
            }
            this->mPieces.push_back({ q, this->mMaterial, page });
        }
    }
    void GeometryContext::drawItemIcon(const ItemIconKey& item, const UiRect& rect) {
        if (auto icon = this->mServices.mItemIcons.icon(item)) this->drawImage(icon->mTexture, rect, icon->mUvRect, 0xffffffffU);
    }
    void GeometryContext::customPass(std::uint32_t id) {
        if (this->mPasses.size() < this->mLimit)
            this->mPasses.push_back({ static_cast<std::uint32_t>(this->mPieces.size()), id });
        else
            this->mRetryCapacity = this->mLimit + 1;
    }
    TransientDraw::TransientDraw(UiServices& services, text::FontSystem& fonts, UiBehaviourSwitches switches)
        : mContext(services, fonts, switches), mBatch(services.mBackend, switches) {
    }
    GeometryContext& TransientDraw::begin(float delta) {
        this->mContext.clear();
        this->mContext.mFrameDelta = delta;
        return this->mContext;
    }
    UiScreenDraw TransientDraw::finish() {
        this->mBatch.write(this->mContext.mPieces, {}, {}, this->mContext.mPasses);
        return this->mBatch.draw();
    }
} // namespace perlin::ui::engine::draw
