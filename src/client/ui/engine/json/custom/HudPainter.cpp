#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace perlin::ui::engine::json {
    namespace {
        const UiValue* hudProperty(const CustomContext& c, std::string_view key) {
            const auto found = c.mProperties.mValues.find(perlin::ui::engine::fnv1a32Hash(key));
            return found == c.mProperties.mValues.end() ? nullptr : &found->second;
        }
        float hudScalar(const UiValue* v, float fallback) {
            if (const auto i = std::get_if<std::int64_t>(v)) return static_cast<float>(*i);
            if (const auto d = std::get_if<double>(v);
                d && std::isfinite(*d) && std::abs(*d) <= std::numeric_limits<float>::max())
                return static_cast<float>(*d);
            return fallback;
        }
    } // namespace
    bool hudFlag(const CustomContext& c, std::string_view key, bool fallback) {
        const auto* value = std::get_if<bool>(hudProperty(c, key));
        return value ? *value : fallback;
    }
    float hudNumber(const CustomContext& c, std::string_view key, float fallback) {
        return hudScalar(hudProperty(c, key), fallback);
    }
    std::string hudString(const CustomContext& c, std::string_view key, std::string_view fallback) {
        const auto* value = std::get_if<std::string>(hudProperty(c, key));
        return value ? *value : std::string(fallback);
    }
    glm::vec4 hudColor(const CustomContext& c, std::string_view key, glm::vec4 fallback) {
        if (!c.mTree || !c.mTree->alive(c.mControl)) return fallback;
        auto value = c.mTree->property(c.mControl, key);
        if (const auto* parts = value.array()) {
            if (parts->size() == 3) fallback.a = 1.f;
            for (std::size_t i{}; i < std::min<std::size_t>(4, parts->size()); ++i)
                fallback[static_cast<int>(i)] =
                    std::clamp(hudScalar((*parts)[i].scalar(), fallback[static_cast<int>(i)]), 0.f, 1.f);
        }
        return fallback;
    }
    glm::vec2 hudExtent(const CustomContext& c) {
        const auto s = c.mInputs.mGuiScale;
        const double scale = std::isfinite(s) && s > 0 ? s : 1.;
        return { layoutNumber(c.mInputs.mExtent.x / scale), layoutNumber(c.mInputs.mExtent.y / scale) };
    }
    bool creativeLike(const HudPresentationState& s) {
        return s.mMode == HudGameMode::Creative || (s.mMode == HudGameMode::Default && s.mWorldMode == HudGameMode::Creative);
    }
    bool isJumpBarVisible(const HudState& h, bool replaced) {
        const auto& s = h.mPresentation;
        return !h.mHideGui && s.mShowProgress && s.mPlayerPresent && !s.mPlayerRemoved && s.mVehicle && s.mVehicle->mSupportsJump
               && (s.mJumpCharge > 0 || (creativeLike(s) && !replaced));
    }
    bool isDashBarVisible(const HudState& h, bool replaced) {
        const auto& s = h.mPresentation;
        return !h.mHideGui && s.mShowProgress && s.mPlayerPresent && !s.mPlayerRemoved && s.mVehicle && s.mVehicle->mCanDash
               && (s.mJumpCharge > 0 || (creativeLike(s) && !replaced) || s.mVehicle->mDashCooldown);
    }
    UiTextureInfo HudPainter::texture(std::string_view path) const {
        return this->mServices.mUi.mAssets.texture(path);
    }
    void HudPainter::update(float dt, const CustomContext& c) {
        this->mCommands.clear();
        this->mCaptions.clear();
        this->paint(c, std::isfinite(dt) ? std::max(dt, 0.f) : 0.f);
    }
    void HudPainter::image(UiTextureHandle t, UiRect rect, glm::vec4 uv, std::uint32_t color, UiMaterial material) {
        if (rect.mSize.x > 0 && rect.mSize.y > 0)
            this->mCommands.push_back(
                { .mKind = HudCommand::Kind::Image,
                  .mRect = rect,
                  .mUv = uv,
                  .mColor = color,
                  .mTexture = t,
                  .mMaterial = material }
            );
    }
    void HudPainter::fill(UiRect rect, std::uint32_t color) {
        if (rect.mSize.x > 0 && rect.mSize.y > 0)
            this->mCommands.push_back({ .mKind = HudCommand::Kind::Rect, .mRect = rect, .mColor = color });
    }
    void HudPainter::nine(UiTextureHandle t, UiRect rect, const NineSlice& slice, std::uint32_t color) {
        this->mCommands.push_back(
            { .mKind = HudCommand::Kind::NineSlice, .mRect = rect, .mColor = color, .mTexture = t, .mSlice = slice }
        );
    }
    void HudPainter::mask(UiTextureId t, UiRect rect, std::uint32_t color) {
        this->mCommands.push_back({ .mKind = HudCommand::Kind::Backend, .mRect = rect, .mColor = color, .mBackend = t });
    }
    void HudPainter::caption(std::string text, glm::vec2 pos, const text::TextStyle& style, const text::TextLayout& layout) {
        this->mCaptions.push_back({ std::move(text), style, layout });
        this->mCommands.push_back(
            {
                .mKind = HudCommand::Kind::Text, .mRect = { pos, layout.mSize },
                     .mCaptionIndex = this->mCaptions.size() - 1
        }
        );
    }
    void HudPainter::draw(DrawContext& draw, const UiRect&) {
        auto* geometry = dynamic_cast<draw::GeometryContext*>(&draw);
        const auto previous = geometry ? geometry->material() : UiMaterial::Premultiplied;
        for (const auto& cmd : this->mCommands) {
            if (geometry) geometry->material(cmd.mMaterial);
            switch (cmd.mKind) {
            case HudCommand::Kind::Image:
                draw.drawImage(cmd.mTexture, cmd.mRect, cmd.mUv, cmd.mColor);
                break;
            case HudCommand::Kind::Rect:
                draw.drawRect(cmd.mRect, cmd.mColor);
                break;
            case HudCommand::Kind::NineSlice:
                draw.drawNineSlice(cmd.mTexture, cmd.mRect, cmd.mSlice, cmd.mColor);
                break;
            case HudCommand::Kind::Backend:
                if (geometry) geometry->backendImage(cmd.mBackend, 0, cmd.mRect, cmd.mUv, cmd.mColor);
                break;
            case HudCommand::Kind::Text:
                if (geometry)
                    geometry->glyphs(this->mCaptions[cmd.mCaptionIndex].mLayout, cmd.mRect.mOrigin);
                else
                    draw.drawText(
                        this->mCaptions[cmd.mCaptionIndex].mText, cmd.mRect.mOrigin, this->mCaptions[cmd.mCaptionIndex].mStyle
                    );
                break;
            }
        }
        if (geometry) geometry->material(previous);
    }
} // namespace perlin::ui::engine::json
