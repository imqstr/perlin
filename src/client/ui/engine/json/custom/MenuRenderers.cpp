#include "client/ui/engine/json/custom/MenuRenderers.hpp"
#include "client/ui/engine/MenuState.hpp"
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/json/custom/InventoryRenderers.hpp"
#include "client/ui/engine/json/custom/MenuCredits.hpp"
#include "client/ui/engine/json/custom/MenuMediaRenderers.hpp"
#include "client/ui/engine/json/custom/MenuQr.hpp"
#include "client/ui/engine/json/custom/MenuSplash.hpp"
#include "client/ui/engine/json/custom/MenuStyle.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/packing.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
namespace perlin::ui::engine::json {
    namespace {
        class Background final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                this->fill({ {}, hudExtent(c) }, 0x7f000000u);
            }
        };
        class TrialTime final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                auto state = menuState(c);
                if (!state || !state->mTrialTicks) return;
                constexpr int TicksPerSecond{ 20 }, SecondsPerMinute{ 60 };
                const auto seconds = std::max<std::int64_t>(0, *state->mTrialTicks) / TicksPerSecond;
                const auto remainder = seconds % SecondsPerMinute;
                auto time = std::to_string(seconds / SecondsPerMinute)
                            + (this->mServices.mSwitches.mTrialPadsSeconds && remainder < 10 ? ":0" : ":")
                            + std::to_string(remainder);
                auto& fonts = this->mServices.mFonts;
                auto text = text::FontAccess::translated(fonts, "trial.pauseScreen.remainingTime", std::move(time));
                auto style = menuStyle(c, fonts);
                this->caption(text, c.mRect.mOrigin, style, fonts.layout(text, style));
            }
        };
        class NameTag final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                const auto* state = menuState(c);
                const auto name =
                    hudString(c, "#playername", state ? std::string_view(state->mFilteredPlayerName) : std::string_view{});
                if (name.empty()) return;
                auto& fonts = this->mServices.mFonts;
                auto& s = this->mServices.mSwitches;
                auto style = menuStyle(c, fonts);
                style.mColor = glm::packUnorm4x8(hudColor(c, "text_color", glm::unpackUnorm4x8(s.mNameTagForeground)));
                auto& layout = fonts.layout(name, style);
                const glm::vec2 pad = glm::clamp(glm::vec2{ hudNumber(c, "#x_padding"), hudNumber(c, "#y_padding") }, 0.f, 4096.f)
                                      * (s.mNamePaddingPerEdge ? 1.f : .5f);
                this->fill(
                    { c.mRect.mOrigin, layout.mSize + pad * 2.f },
                    glm::packUnorm4x8(hudColor(c, "background_color", glm::unpackUnorm4x8(s.mNameTagBackground)))
                );
                this->caption(name, c.mRect.mOrigin + pad, style, layout);
            }
        };
        class Banner final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                const auto* state = menuState(c);
                if (!state) return;
                auto item = hudString(c, "#banner_item");
                if (item.empty()) item = inventoryItemKey(c).mItem;
                const auto it = state->mBanners.find(item);
                if (it == state->mBanners.end()) return;
                const auto& banner = it->second;
                auto rect = c.mRect;
                if (this->mServices.mSwitches.mBannerPreserveAspect && std::isfinite(banner.mAspect) && banner.mAspect > 0) {
                    rect.mSize.x = std::min(rect.mSize.x, rect.mSize.y * banner.mAspect);
                    rect.mSize.y = std::min(rect.mSize.y, rect.mSize.x / banner.mAspect);
                    rect.mOrigin += (c.mRect.mSize - rect.mSize) * .5f;
                }
                auto uv = this->mServices.mSwitches.mBannerUseFrontUv ? banner.mFrontUv : glm::vec4{ 0, 0, 1, 1 };
                if (!std::isfinite(uv.x) || !std::isfinite(uv.y) || !std::isfinite(uv.z) || !std::isfinite(uv.w)) return;
                const auto draw = [&](const MenuBannerLayer& layer) {
                    auto image = this->texture(layer.mTexture);
                    if (image.mStatus != UiAssetStatus::Ready) return false;
                    this->image(image.mHandle, rect, uv, layer.mDye);
                    return true;
                };
                if (!draw(banner.mBase)) return;
                constexpr std::size_t MaxPatterns{ 128 };
                for (std::size_t i{}; i < std::min(banner.mPatterns.size(), MaxPatterns); ++i)
                    draw(banner.mPatterns[i]);
            }
        };
        class DebugText final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            void paint(const CustomContext& c, float) override {
                const auto* state = menuState(c);
                if (!state || !state->mDebugEnabled) return;
                auto& fonts = this->mServices.mFonts;
                const auto style = menuStyle(c, fonts);
                auto pos = c.mRect.mOrigin;
                constexpr std::size_t MaxLines{ 256 };
                for (std::size_t i{};
                     i < std::min(state->mDebugLines.size(), MaxLines) && pos.y < c.mRect.mOrigin.y + c.mRect.mSize.y;
                     ++i) {
                    auto line = state->mDebugLines[i].substr(0, 4096);
                    const auto& layout = fonts.layout(line, style);
                    this->caption(line, pos, style, layout);
                    pos.y += std::max(1.f, layout.mSize.y);
                }
            }
        };
    } // namespace
    void registerMenuRenderers(CustomRendererRegistry& registry, HudRenderServices services) {
        registerMenuCredits(registry, services);
        registerMenuMedia(registry, services);
        registerMenuSplash(registry, services);
        registerMenuQr(registry, services);
        registry.add("background_renderer", [services] { return std::make_unique<Background>(services); });
        registry.add("trial_time_renderer", [services] { return std::make_unique<TrialTime>(services); });
        registry.add("name_tag_renderer", [services] { return std::make_unique<NameTag>(services); });
        registry.add("banner_pattern_renderer", [services] { return std::make_unique<Banner>(services); });
        registry.add("debug_screen_renderer", [services] { return std::make_unique<DebugText>(services); });
    }
} // namespace perlin::ui::engine::json
