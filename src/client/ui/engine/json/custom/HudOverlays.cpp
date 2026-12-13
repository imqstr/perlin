#include "client/ui/engine/json/custom/HudOverlays.hpp"
#include "client/ui/engine/HudSnapshot.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/json/input/InputHistory.hpp"
#include "client/ui/engine/json/layout/LayoutMath.hpp"
#include "client/ui/engine/util/FiniteClamp.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/packing.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <numbers>
#include <span>
#include <vector>

namespace perlin::ui::engine::json {
    namespace {
        constexpr std::uint32_t Black{ 0xff000000u };
        constexpr unsigned MaskSide{ 128 };
        constexpr unsigned MaskSamples{ 2 };
        float vignetteWeight(float x, float y) {
            const auto a = std::min(x, 1.f - x), b = std::min(y, 1.f - y);
            const auto side = std::min(a, b), diagonal = std::max(a, b);
            // These planes meet along the corner-to-octagon triangle edges.
            return std::clamp(std::max(1.f - 10.f * side, 1.f - 1.25f * diagonal - 3.75f * side), 0.f, 1.f);
        }
        class OverlayMask {
        public:
            explicit OverlayMask(IUiRenderBackend& backend) : mBackend(backend) {
            }
            ~OverlayMask() {
                if (this->mId != UiTextureId{}) this->mBackend.destroy(this->mId);
            }
            OverlayMask(const OverlayMask&) = delete;
            OverlayMask& operator=(const OverlayMask&) = delete;
            UiTextureId texture(int segments, float hollowFraction) {
                if (this->mId != UiTextureId{} && this->mSegments == segments && this->mHollowFraction == hollowFraction)
                    return this->mId;
                const auto id = this->mBackend.createTextureArray(
                    {
                        { MaskSide, MaskSide },
                        1
                }
                );
                if (id == UiTextureId{}) return {};
                const double half = segments > 0 ? std::numbers::pi / segments : 0.;
                const double apothem = std::cos(half);
                std::vector<std::uint32_t> pixels(MaskSide * MaskSide);
                for (unsigned y{}; y < MaskSide; ++y)
                    for (unsigned x{}; x < MaskSide; ++x) {
                        float weight{};
                        for (unsigned j{}; j < MaskSamples; ++j)
                            for (unsigned i{}; i < MaskSamples; ++i) {
                                const float u = (float(x) + (float(i) + .5f) / MaskSamples) / MaskSide;
                                const float v = (float(y) + (float(j) + .5f) / MaskSamples) / MaskSide;
                                if (!segments)
                                    weight += vignetteWeight(u, v);
                                else {
                                    const double dx = 2. * u - 1., dy = 2. * v - 1.;
                                    const auto angle = std::remainder(std::atan2(dy, dx) - half, 2. * half);
                                    const auto radial = std::hypot(dx, dy) * std::cos(angle);
                                    if (radial <= apothem && radial >= apothem * hollowFraction) weight += 1.f;
                                }
                            }
                        const float alpha = weight / (MaskSamples * MaskSamples);
                        pixels[y * MaskSide + x] = glm::packUnorm4x8(segments ? glm::vec4(alpha) : glm::vec4(0, 0, 0, alpha));
                    }
                this->mBackend.writeTexture(
                    id,
                    0,
                    {
                        { 0,        0        },
                        { MaskSide, MaskSide }
                },
                    std::as_bytes(std::span(pixels))
                );
                if (this->mId != UiTextureId{}) this->mBackend.destroy(this->mId);
                this->mId = id;
                this->mSegments = segments;
                this->mHollowFraction = hollowFraction;
                return this->mId;
            }

        private:
            IUiRenderBackend& mBackend;
            UiTextureId mId{};
            int mSegments{};
            float mHollowFraction{};
        };
        class Vignette final : public HudPainter {
        public:
            explicit Vignette(HudRenderServices services) : HudPainter(services), mMask(services.mUi.mBackend) {
            }

        private:
            OverlayMask mMask;
            float mSmooth{};
            float mMeshAlpha{};
            void paint(const CustomContext& c, float) override {
                if (!c.mInputs.mHud) return;
                const auto& p = c.mInputs.mHud->mPresentation;
                if (!p.mFancyGraphics) return;
                const float y = std::isfinite(p.mCameraY) ? static_cast<float>(std::clamp(p.mCameraY / 60., 0., 1.)) : 0.f;
                const auto ambient = finiteClamp(p.mAmbient, 0.f, 0.f, 1.f);
                const float light = std::min(1.f, ambient + .7f * y);
                this->mSmooth += (light - this->mSmooth) * .95f;
                const auto* node = c.mTree && c.mTree->alive(c.mControl) ? &c.mTree->node(c.mControl) : nullptr;
                const bool overridePresent =
                    c.mProperties.mValues.contains(perlin::ui::engine::fnv1a32Hash("opacity_override"))
                    || (node && (node->mProperties.contains("opacity_override") || node->mBag.contains("opacity_override")));
                const auto opacity =
                    overridePresent ? std::clamp(hudNumber(c, "opacity_override", 0.f), 0.f, 1.f) : this->mSmooth;
                const float alpha = .9f * (1.f - opacity);
                constexpr float Threshold{ .02f };
                if (std::abs(this->mMeshAlpha - alpha) > Threshold) this->mMeshAlpha = alpha;
                if (alpha <= Threshold) return;
                auto mask = this->mMask.texture(0, 0.f);
                if (mask != UiTextureId{})
                    this->mask(mask, { {}, layoutSize(hudExtent(c)) }, glm::packUnorm4x8({ 1, 1, 1, this->mMeshAlpha }));
            }
        };
        class CameraOverlay final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            std::uint64_t mSequence{};
            bool mIdle{};
            void paint(const CustomContext& c, float) override {
                if (!c.mInputs.mHud) return;
                const auto& hud = *c.mInputs.mHud;
                const auto& camera = hud.mPresentation.mCamera;
                if (this->mSequence != camera.mCaptureSequence) {
                    this->mSequence = camera.mCaptureSequence;
                    this->mIdle = false;
                }
                if (!this->mSequence || this->mIdle) return;
                const double elapsed = camera.mSimulationSeconds - camera.mStartedAt;
                if (!std::isfinite(elapsed) || elapsed < 0) return;
                auto duration = [](float value) -> double { return std::isfinite(value) ? std::max(0.f, value) : 0.; };
                const auto bars = duration(camera.mBarsDuration), shutter = duration(camera.mShutterDuration),
                           picture = duration(camera.mPictureDuration);
                const auto slide = std::min(picture, duration(camera.mSlideDuration));
                const double remaining = bars + shutter + picture - elapsed;
                const bool sliding = elapsed >= bars + shutter && slide > 0 && remaining <= slide;
                if (remaining <= 0 || (!camera.mHeld && !sliding)) {
                    this->mIdle = true;
                    return;
                }
                if (hud.mHideGui) return;
                const auto size = layoutSize(hudExtent(c));
                double ratio{};
                if (elapsed < bars)
                    ratio = finiteClamp(camera.mBarsRatio, 0, 0, 1) * elapsed / bars;
                else {
                    const auto r = sliding ? remaining / slide : 1.;
                    const float side = .8f * size.y;
                    if (camera.mPhoto)
                        this->image(
                            *camera.mPhoto,
                            {
                                { (size.x - side) * .5f, (size.y - side) + static_cast<float>(1. - r) * size.y - 22.f },
                                { side,                  side                                                         }
                        }
                        );
                    if (elapsed < bars + shutter)
                        ratio = finiteClamp(camera.mShutterRatio, 0, 0, 1) * (1. - (elapsed - bars) / shutter);
                }
                const float height = size.y * static_cast<float>(ratio) * .5f;
                if (height > 0) {
                    this->fill(
                        {
                            {},
                            { size.x, height }
                    },
                        Black
                    );
                    this->fill(
                        {
                            { 0,      size.y - height },
                            { size.x, height          }
                    },
                        Black
                    );
                }
            }
        };
        class TouchIndicator final : public HudPainter {
        public:
            explicit TouchIndicator(HudRenderServices services)
                : HudPainter(services), mMask(services.mUi.mBackend), mDisc(services.mUi.mBackend) {
            }

        private:
            OverlayMask mMask;
            OverlayMask mDisc;
            float mFade{};
            void paint(const CustomContext& c, float) override {
                if (!c.mInputs.mHud) return;
                const auto& hud = *c.mInputs.mHud;
                const auto& p = hud.mPresentation;
                const auto progress = finiteClamp(p.mBreakProgress, 0, 0, 1);
                if (hud.mHideGui || !p.mShowIndicator || !p.mFreeAim || (p.mHeldItem == HudAimItem::Bow && p.mUsingHeldItem))
                    return;
                const auto* input = this->mServices.mInput;
                const bool target =
                    input && input->held({ InputMode::Touch, perlin::ui::engine::fnv1a32Hash("button.turn_interact"), true });
                this->mFade = std::clamp(this->mFade + (target ? .02f : -.04f), 0.f, 1.f);
                if (!this->mFade && !progress) return;
                constexpr int Segments{ 24 };
                constexpr float Inner{ .95f };
                const float meshRadius = std::min(40.f, std::max(0, p.mTouchDpi) * .472440f * .333300f);
                const float scale = c.mInputs.mGuiScale;
                if (!meshRadius || !(scale > 0.f) || !std::isfinite(scale) || !std::isfinite(p.mPointer.x)
                    || !std::isfinite(p.mPointer.y))
                    return;
                const float radius = layoutNumber(3.5 * meshRadius / scale);
                const auto color = glm::packUnorm4x8({ 1, 1, 1, this->mFade * (p.mHitInRange ? .8f : .4f) });
                auto shape = [&](OverlayMask& mask, float r, float hole) {
                    if (auto id = mask.texture(Segments, hole); id != UiTextureId{})
                        this->mask(id, { p.mPointer - glm::vec2(r), glm::vec2(2.f * r) }, color);
                };
                shape(this->mMask, radius, Inner);
                if (progress > 0) shape(this->mDisc, radius * Inner * (.5f + .5f * progress), 0.f);
            }
        };
        class ProgressBar final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                const bool storage = hudFlag(c, "is_storage_bar"), durability = hudFlag(c, "is_durability");
                const bool touch = c.mInputs.mHud && c.mInputs.mHud->mPresentation.mPointerMode == HudPointer::Touch;
                if (!hudFlag(c, !storage && (touch || durability) ? "#touch_progress_bar_visible" : "#progress_bar_visible"))
                    return;
                const auto total = hudNumber(c, "#progress_bar_total_amount"),
                           current = hudNumber(c, "#progress_bar_current_amount");
                const float r = total > 0 ? static_cast<float>(std::clamp(double(current) / total, 0., 1.)) : 0.f;
                const bool shadow = hudFlag(c, "drop_shadow");
                constexpr float Inset{ 1.f };
                const auto size = layoutSize(c.mRect.mSize) + glm::vec2(shadow ? Inset : 0.f);
                const auto scale = std::isfinite(c.mInputs.mGuiScale) && c.mInputs.mGuiScale > 0 ? c.mInputs.mGuiScale : 1.f;
                auto snapped = [&](double v) { return layoutNumber(std::trunc(v * scale) / scale); };
                auto rectangle = [&](float w, float h, std::uint32_t tint) {
                    const glm::vec2 start{ snapped(c.mRect.mOrigin.x), snapped(c.mRect.mOrigin.y) };
                    const glm::vec2 end{ snapped(double(c.mRect.mOrigin.x) + w), snapped(double(c.mRect.mOrigin.y) + h) };
                    this->fill({ start, end - start }, tint);
                };
                if (shadow) rectangle(size.x, size.y, Black);
                auto primary = hudColor(c, "primary_color", { 0, 1, 0, 1 });
                auto secondary = hudColor(c, "secondary_color", { .3f, .3f, .3f, 1 });
                if (durability) {
                    primary = { std::min(1.f, 2.f * (1.f - r)), std::min(1.f, 2.f * r), 0.f, 1.f };
                    secondary = { 0, 0, 0, 1 };
                }
                if (storage && r == 1) primary = hudColor(c, "full_storage_color", primary);
                primary.a = 1.f;
                secondary.a = 1.f;
                const auto available = size.x - Inset;
                float filled = storage                     ? std::min(size.x, std::floor((size.x - 1.f) * r + 1.f))
                               : hudFlag(c, "round_value") ? std::ceil(r * size.x)
                                                           : std::floor(r * size.x);
                rectangle(available, size.y - Inset, glm::packUnorm4x8(secondary));
                rectangle(std::min(available, filled), size.y - Inset, glm::packUnorm4x8(primary));
            }
        };
    } // namespace
    void registerHudOverlays(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("camera_renderer", [services] { return std::make_unique<CameraOverlay>(services); });
        registry.add("vignette_renderer", [services] { return std::make_unique<Vignette>(services); });
        registry.add("progress_bar_renderer", [services] { return std::make_unique<ProgressBar>(services); });
        registry.add("progress_indicator_renderer", [services] { return std::make_unique<TouchIndicator>(services); });
    }
} // namespace perlin::ui::engine::json
