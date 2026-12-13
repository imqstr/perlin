#include "client/ui/engine/json/custom/HudDetails.hpp"

#include "client/ui/engine/HudSnapshot.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiEvents.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include "client/ui/engine/util/FiniteClamp.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include "client/ui/engine/util/Utf8Prefix.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>
#include <map>
#include <memory>
#include <numbers>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t MaxEffectId{ 37 };
        constexpr std::size_t MaxWaypoints{ 1024 };
        constexpr float MaxGuiExtent{ 16777216.f };
        constexpr std::uint32_t White{ 0xffffffffu };
        float opacity(float a) {
            return finiteClamp(a, 0.f, 0.f, 1.f);
        }
        std::uint32_t whiteAlpha(float a) {
            return 0x00ffffffu | (static_cast<std::uint32_t>(std::lround(opacity(a) * 255.f)) << 24);
        }
        bool ready(const UiTextureInfo& info) {
            return info.mStatus == UiAssetStatus::Ready && info.mSize.x && info.mSize.y;
        }
        bool finitePoint(glm::vec2 point) {
            return std::isfinite(point.x) && std::isfinite(point.y) && std::abs(point.x) <= MaxGuiExtent
                   && std::abs(point.y) <= MaxGuiExtent;
        }
        bool usable(UiRect rect) {
            return finitePoint(rect.mOrigin) && finitePoint(rect.mSize) && rect.mSize.x > 0.f && rect.mSize.y > 0.f;
        }

        class HoverText final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                if (!(c.mAlpha > 0.f) || !finitePoint(c.mRect.mOrigin)) return;
                const auto found = c.mProperties.mValues.find(perlin::ui::engine::fnv1a32Hash("#hover_text"));
                if (found == c.mProperties.mValues.end()) return;
                auto input = std::get_if<std::string>(&found->second);
                if (!input || input->empty()) return;
                constexpr std::size_t MaxTextBytes{ 8192 };
                std::string text = input->substr(0, perlin::ui::engine::utf8PrefixLength(*input, MaxTextBytes, MaxTextBytes));
                const auto border = this->texture("textures/ui/purpleBorder");
                if (!ready(border)) return;
                const auto extent = hudExtent(c);
                if (!usable({ {}, extent })) return;
                const auto* hud = c.mInputs.mHud;
                const auto mode = hud ? hud->mPresentation.mPointerMode : HudPointer::Mouse;
                auto anchor = c.mRect.mOrigin;
                if (hud && (mode == HudPointer::Mouse || mode == HudPointer::Gamepad)) anchor = hud->mPresentation.mPointer;
                if (hud && mode == HudPointer::Gamepad && hud->mPresentation.mFocusCenter)
                    anchor = *hud->mPresentation.mFocusCenter;
                if (mode == HudPointer::Directional) anchor = c.mRect.mOrigin + c.mRect.mSize * .5f;
                if (!finitePoint(anchor)) return;
                text::TextStyle style;
                auto& fonts = this->mServices.mFonts;
                style.mFont = text::FontAccess::font(fonts, hudString(c, "font_type", "default"));
                style.mSize = finiteClamp(hudNumber(c, "font_scale_factor", 1.f), 1.f, 0.f, 256.f);
                style.mColor = White;
                style.mShadow = false;
                style.mWrapWidth = std::clamp(hudNumber(c, "hover_text_max_width"), 0.f, MaxGuiExtent);
                text::TextOptions options;
                options.mLocalize = false;
                options.mEnableProfanityFilter = true;
                text::FontAccess::options(fonts, std::move(options));
                const auto& layout = fonts.layout(text, style);
                const auto size = layout.mSize + glm::vec2(8.f);
                glm::vec2 offset{ 10.f, mode == HudPointer::Mouse ? -10.f : 10.f };
                if (anchor.x + offset.x + size.x > extent.x) offset.x = -10.f - size.x;
                const bool strip = mode == HudPointer::Gamepad || (hud && hud->mPresentation.mUsesController);
                const double scale = std::isfinite(c.mInputs.mGuiScale) && c.mInputs.mGuiScale > 0.f ? c.mInputs.mGuiScale : 1.;
                const float bottom = strip ? layoutNumber(std::max(0., double(c.mInputs.mExtent.y) - 60.) / scale) : extent.y;
                offset.y = std::min(offset.y, bottom - size.y - anchor.y);
                if (anchor.x + offset.x < 0.f) offset = { -size.x * .5f, -size.y };
                const UiRect box{ anchor + offset, size };
                this->nine(border.mHandle, box, border.mNineSlice.value_or(NineSlice{ glm::vec4(3.f), glm::vec2(22.f) }));
                this->caption(text, box.mOrigin + glm::vec2(5.f), style, layout);
                auto& events = this->mServices.mUi.mEvents;
                if (c.mTransient && events.wants(UiEventKind::HoverBox)) {
                    bool cancel{};
                    events.hoverBox(*c.mTransient, box, text, cancel);
                    if (cancel) this->mCommands.clear();
                }
            }
        };

        class MobEffects final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            struct EffectSlot {
                std::string mPath{};
                float mProgress{};
                std::int32_t mTicks{};
                bool mAmbient{};
                bool mInfinite{};
            };
            std::array<EffectSlot, MaxEffectId + 1> mSlots{};
            float mPreviousStartX{};
            void paint(const CustomContext& c, float) override {
                const auto* hud = c.mInputs.mHud;
                if (!hud || !hud->mPresentation.mPlayerPresent || hud->mPresentation.mPlayerRemoved) {
                    this->mSlots = {};
                    return;
                }
                const auto& view = hud->mPresentation;
                const auto input =
                    std::span<const HudEffect>{ hud->mEffects }.first(std::min(hud->mEffects.size(), MaxHudEffectRecords));
                std::array<const HudEffect*, MaxEffectId + 1> active{};
                for (const auto& effect : input)
                    if (effect.mId && effect.mId <= MaxEffectId && !active[effect.mId]) active[effect.mId] = &effect;
                for (std::size_t i{ 1 }; i < active.size(); ++i) {
                    auto& slot = this->mSlots[i];
                    const auto* source = active[i];
                    if (source) {
                        if (!source->mShowIcon || source->mIconPath.empty() || source->mIconPath.size() > 512) {
                            slot = {};
                            continue;
                        }
                        slot.mPath = source->mIconPath;
                        slot.mTicks = source->mDurationTicks;
                        slot.mInfinite = source->mInfinite;
                        slot.mAmbient = source->mAmbient;
                    } else {
                        slot.mTicks = 0;
                        slot.mInfinite = false;
                    }
                    const bool alive = slot.mTicks > 0 || slot.mInfinite;
                    const float step = (1.f - slot.mProgress) * .2f + (alive ? .05f : .01f);
                    slot.mProgress = std::clamp(slot.mProgress + (alive ? step : -step), 0.f, 1.f);
                    if (slot.mProgress == 0.f) slot = {};
                }
                if (hud->mHideGui || !view.mShowEffects || !usable(c.mRect) || !(c.mAlpha > 0.f)) return;
                const auto normal = this->texture("textures/ui/hud_mob_effect_background"),
                           ambient = this->texture("textures/ui/hud_mob_ambient_effect_background");
                if (!ready(normal) || !ready(ambient)) return;
                const bool touch = view.mPointerMode == HudPointer::Touch;
                const float scale = finiteClamp(c.mInputs.mGuiScale, 1.f, .01f, 256.f);
                const float units = this->mServices.mSwitches.mEffectsPixelLayout ? scale : 1.f;
                const float side = std::trunc(std::min(18.f * scale, 10.f * (c.mInputs.mExtent.y / 192.f + 1.5f)));
                if (side < 1.f) return;
                const float pitch = side + 4.f;
                const auto width = c.mRect.mSize.x * units;
                const float health =
                    finiteClamp(hud->mMaxHealth, 0.f, 0.f, MaxGuiExtent) + finiteClamp(hud->mAbsorption, 0.f, 0.f, MaxGuiExtent);
                const float rowsOfHearts =
                    view.mReservedHeartRows ? static_cast<float>(*view.mReservedHeartRows) : std::ceil(health / 20.f);
                const float heartArea = view.mReserveHeartRows ? 10.f * std::max(2.f, rowsOfHearts) * scale : 0.f;
                const float start = finiteClamp(view.mSafeTopPixels, 0.f, 0.f, MaxGuiExtent) + heartArea + 18.f * scale + 4.f;
                const auto safe =
                    ((1.f - finiteClamp(view.mSafeZoneX, 1.f, 0.f, 1.f)) + finiteClamp(view.mScreenPositionX, 0.f, -1.f, 1.f))
                    * c.mInputs.mExtent.x * .5f;
                const auto rows = std::trunc((c.mRect.mSize.y * units - 3.f * pitch) / pitch);
                const auto cells = std::max(1.f, std::trunc((this->mPreviousStartX + width + 2.f * side + 8.f) / pitch));
                std::size_t ordinal{};
                auto imageAt = [&](UiTextureHandle handle, glm::vec2 pos, float extent, float alpha) {
                    this->image(handle, { pos / units, glm::vec2(extent / units) }, { 0, 0, 1, 1 }, whiteAlpha(alpha));
                };
                for (const auto& slot : this->mSlots) {
                    if (!(slot.mProgress > 0.f) || (!touch && rows < 1.f)) continue;
                    const auto icon = this->texture(slot.mPath);
                    if (!ready(icon)) continue;
                    this->mPreviousStartX = touch ? 0.f : 16.f + side;
                    const float k = static_cast<float>(ordinal++);
                    const float count = touch ? cells : rows;
                    const auto col = std::floor(k / count), row = std::fmod(k, count);
                    const float slide = (col + 1.f) * 2.f * side * (1.f - slot.mProgress);
                    glm::vec2 pos{ std::trunc(width + c.mRect.mOrigin.x * units + safe - 16.f - side - pitch * col) + slide,
                                   start + pitch * (1.f + row) };
                    if (touch) {
                        pos.y = start - side - 2.f;
                        pos.x = view.mLeftHanded ? pitch * (col + row) + safe - slide
                                                 : std::trunc(width + safe - side - pitch * col) + slide - pitch * row;
                    }
                    imageAt(slot.mAmbient ? ambient.mHandle : normal.mHandle, pos - glm::vec2(2.f), pitch, 1.f);
                    const float flash = !slot.mAmbient && !slot.mInfinite && slot.mTicks < 200
                                            ? .5f + .25f * std::cos(std::max(0, slot.mTicks) * .6283185f)
                                            : 1.f;
                    imageAt(icon.mHandle, pos, side, flash);
                }
                if (view.mEditingHud) {
                    constexpr std::array<std::string_view, 6> Preview{
                        "textures/ui/weakness_effect", "textures/ui/wither_effect",   "textures/ui/regeneration_effect",
                        "textures/ui/slowness_effect", "textures/ui/strength_effect", "textures/ui/speed_effect"
                    };
                    const float iconSide = 18.f * scale, cell = iconSide + 4.f;
                    glm::vec2 pos{ finiteClamp(view.mReservedLeftPixels, 0.f, -MaxGuiExtent, MaxGuiExtent), start - cell };
                    for (auto path : Preview) {
                        const auto icon = this->texture(path);
                        if (ready(icon)) {
                            imageAt(normal.mHandle, pos, cell, .25f);
                            imageAt(icon.mHandle, pos + glm::vec2(4.f), iconSide, .25f);
                            ++ordinal;
                        }
                        pos.x += cell;
                    }
                }
                auto& events = this->mServices.mUi.mEvents;
                if (ordinal && c.mTransient && events.wants(UiEventKind::MobEffects)) {
                    bool cancel{};
                    events.mobEffects(*c.mTransient, c.mRect, input, cancel);
                    if (cancel) this->mCommands.clear();
                }
            }
        };
        bool waypointPosition(glm::dvec3 v) {
            constexpr double Limit{ 1.e12 };
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) && std::abs(v.x) <= Limit
                   && std::abs(v.y) <= Limit && std::abs(v.z) <= Limit;
        }
        class Locator final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            struct Marker {
                const HudWaypoint* mPoint{};
                glm::dvec3 mDirection{};
                double mDistance{};
            };
            std::map<std::uint64_t, glm::dvec3> mShown{};
            void paint(const CustomContext& c, float dt) override {
                const auto* hud = c.mInputs.mHud;
                if (!hud || !hud->mPresentation.mPlayerPresent || hud->mPresentation.mPlayerRemoved) {
                    this->mShown.clear();
                    return;
                }
                const auto& view = hud->mPresentation;
                const bool replaced = hudFlag(c, "replaced_while_inactive");
                if (hud->mHideGui || !view.mShowLocator || isJumpBarVisible(*hud, replaced) || isDashBarVisible(*hud, replaced)
                    || !usable(c.mRect) || !(c.mAlpha > 0.f))
                    return;
                if (view.mLocatorBackground.empty() || view.mLocatorBackground.size() > 512) return;
                const auto bg = this->texture(view.mLocatorBackground);
                if (!ready(bg) || !bg.mNineSlice) return;
                this->nine(bg.mHandle, c.mRect, *bg.mNineSlice);
                const auto forward = view.mCameraForward;
                if (!waypointPosition(forward) || !waypointPosition(view.mPlayerPosition)
                    || std::hypot(forward.x, forward.z) == 0.)
                    return;
                std::map<std::uint64_t, glm::dvec3> current;
                std::vector<Marker> ordered;
                const auto points =
                    std::span<const HudWaypoint>(view.mWaypoints).first(std::min(view.mWaypoints.size(), MaxWaypoints));
                ordered.reserve(points.size());
                for (const auto& wp : points) {
                    if (!wp.mActive || !waypointPosition(wp.mPosition) || current.contains(wp.mId)) continue;
                    const auto target = wp.mPosition - view.mPlayerPosition;
                    const auto distance = std::hypot(target.x, target.y, target.z);
                    const auto t = std::clamp((distance * distance - 256.) / 3840., 0., 1.);
                    auto shown = wp.mPosition;
                    if (auto prev = this->mShown.find(wp.mId); prev != this->mShown.end()) {
                        const auto factor = -std::expm1(-std::numbers::ln2 * (20. - 18. * t) * dt);
                        shown = prev->second + (wp.mPosition - prev->second) * factor;
                    }
                    current.emplace(wp.mId, shown);
                    ordered.push_back({ &wp, shown - view.mPlayerPosition, distance });
                }
                this->mShown = std::move(current);
                std::stable_sort(ordered.begin(), ordered.end(), [](const Marker& a, const Marker& b) {
                    return a.mDistance > b.mDistance;
                });
                const auto yaw = std::atan2(forward.x, forward.z),
                           pitch = std::atan2(forward.y, std::hypot(forward.x, forward.z));
                constexpr double HalfRange{ std::numbers::pi / 3. };
                constexpr std::array<std::string_view, 4> Dots{ "textures/ui/locator_bar_dot_0",
                                                                "textures/ui/locator_bar_dot_1",
                                                                "textures/ui/locator_bar_dot_2",
                                                                "textures/ui/locator_bar_dot_3" };
                const bool blink = std::isfinite(c.mInputs.mTimeSeconds) && std::fmod(c.mInputs.mTimeSeconds, .7) > .45;
                const auto fov = (std::isfinite(view.mVerticalFovDegrees) ? std::clamp(view.mVerticalFovDegrees, 1., 179.) : 70.)
                                 * std::numbers::pi / 180.;
                double cosine = std::cos(hud->mFirstPerson ? fov : std::numbers::pi - fov);
                if (this->mServices.mSwitches.mLocatorWorldFrustum) {
                    const auto direction = glm::normalize(forward);
                    const auto up = glm::normalize(glm::dvec3(0., 1., 0.) - direction * direction.y);
                    auto a = direction * std::sin(fov * .5) + up * std::cos(fov * .5);
                    auto b = direction * std::sin(fov * .5) - up * std::cos(fov * .5);
                    if (view.mVerticalFrustumNormals) {
                        const auto& n = *view.mVerticalFrustumNormals;
                        if (waypointPosition(n[0]) && waypointPosition(n[1]) && glm::length(n[0]) > 1.e-9
                            && glm::length(n[1]) > 1.e-9) {
                            a = glm::normalize(n[0]);
                            b = glm::normalize(n[1]);
                        }
                    }
                    if (hud->mFirstPerson) {
                        a.y = -a.y;
                        a.z = -a.z;
                    }
                    cosine = glm::dot(a, b);
                }
                const auto threshold = .425 * std::acos(std::clamp(cosine, -1., 1.));
                for (const auto& marker : ordered) {
                    const auto dir = marker.mDirection;
                    const auto horizontal = std::hypot(dir.x, dir.z);
                    if (horizontal == 0. && dir.y == 0.) continue;
                    const auto angle =
                        horizontal > 0. ? std::remainder(std::atan2(dir.x, dir.z) - yaw, 2. * std::numbers::pi) : 0.;
                    const auto elevation = std::atan2(dir.y, horizontal) - pitch;
                    const auto fraction = std::clamp(.5 + angle / (2. * HalfRange), 0., 1.);
                    const bool onBar = std::abs(angle) <= HalfRange + 1.e-12;
                    if (!onBar) continue;
                    const auto& wp = *marker.mPoint;
                    constexpr std::array<double, 3> Distances{ 128., 230., 332. };
                    const auto index = static_cast<std::size_t>(
                        std::upper_bound(Distances.begin(), Distances.end(), marker.mDistance) - Distances.begin()
                    );
                    constexpr std::array<float, 4> Scales{ 1.f, 1.f, .6f, .2f };
                    std::string_view path = wp.mStyleTexture.empty() ? Dots[index] : std::string_view(wp.mStyleTexture);
                    auto scale = wp.mStyleScale.value_or(wp.mStyleTexture.empty() ? glm::vec2(Scales[index]) : glm::vec2(1.f));
                    if (!wp.mStyleBands.empty()) {
                        constexpr std::size_t MaxStyleBands{ 64 };
                        const auto bands = std::span<const HudWaypointBand>(wp.mStyleBands)
                                               .first(std::min(wp.mStyleBands.size(), MaxStyleBands));
                        const auto band = std::find_if(bands.begin(), bands.end(), [&](const HudWaypointBand& b) {
                            return b.mMinDistance >= 0. && marker.mDistance >= b.mMinDistance
                                   && marker.mDistance < b.mMaxDistance;
                        });
                        if (band == bands.end()) continue;
                        path = band->mTexture;
                        scale = band->mScale;
                    }
                    if (path.size() > 512 || path.empty()) continue;
                    const auto dot = this->texture(path);
                    if (!wp.mPortrait && !ready(dot)) continue;
                    if (!finitePoint(scale) || scale.x <= 0.f || scale.y <= 0.f) continue;
                    const auto markerSize = scale * 5.f + std::max(0.f, c.mRect.mSize.y - 3.f);
                    auto origin = [&](glm::vec2 sz) {
                        const auto pad = std::min(2.f, (c.mRect.mSize.x - sz.x) * .5f);
                        return c.mRect.mOrigin
                               + glm::vec2{ pad + static_cast<float>(fraction) * (c.mRect.mSize.x - sz.x - 2.f * pad),
                                            (c.mRect.mSize.y - sz.y) * .5f + (blink ? 1.5f : .5f) };
                    };

                    this->image(
                        wp.mPortrait.value_or(dot.mHandle), { origin(markerSize), markerSize }, { 0, 0, 1, 1 }, wp.mColor
                    );
                    if (std::abs(elevation) >= threshold) {
                        const auto arrow = this->texture(
                            elevation > -threshold ? "textures/ui/locator_arrow_up" : "textures/ui/locator_arrow_down"
                        );
                        if (!ready(arrow)) continue;
                        const glm::vec2 arrowSize{ c.mRect.mSize.y + 2.f, c.mRect.mSize.y - 1.f };
                        if (arrowSize.y <= 0.f) continue;
                        auto pos = origin(arrowSize);
                        pos.y = c.mRect.mOrigin.y + (c.mRect.mSize.y - arrowSize.y) * .5f
                                + (elevation > -threshold ? -1.f : 1.f) * (c.mRect.mSize.y + (blink ? 1.5f : .5f));
                        this->image(arrow.mHandle, { pos, arrowSize }, { 0, 0, 1, 1 }, wp.mColor);
                    }
                }
            }
        };
    } // namespace
    void registerHudDetails(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("hover_text_renderer", [services] { return std::make_unique<HoverText>(services); });
        registry.add("mob_effects_renderer", [services] { return std::make_unique<MobEffects>(services); });
        registry.add("locator_bar", [services] { return std::make_unique<Locator>(services); });
    }
} // namespace perlin::ui::engine::json
