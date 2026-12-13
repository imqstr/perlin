#include "client/ui/engine/json/custom/MenuSplash.hpp"
#include "client/ui/engine/MenuSplashState.hpp"
#include "client/ui/engine/MenuState.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/draw/DrawContext.hpp"
#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include "client/ui/engine/util/Utf8Decode.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/packing.hpp>
#include <glm/vec2.hpp>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
namespace perlin::ui::engine::json {
    namespace {
        class Gradient final : public ICustomRenderer {
        public:
            explicit Gradient(const UiBehaviourSwitches& switches) : mSwitches(switches) {
            }
            void update(float, const CustomContext& c) override {
                this->mFirst = glm::packUnorm4x8(hudColor(c, "color1", glm::unpackUnorm4x8(this->mSwitches.mGradientColor1)));
                this->mLast = glm::packUnorm4x8(hudColor(c, "color2", glm::unpackUnorm4x8(this->mSwitches.mGradientColor2)));
                if (this->mSwitches.mGradientReverseEndpoints) std::swap(this->mFirst, this->mLast);
                this->mHorizontal = hudString(c, "gradient_direction") == "horizontal";
            }
            void draw(DrawContext& draw, const UiRect& rect) override {
                if (auto* ctx = dynamic_cast<draw::GeometryContext*>(&draw))
                    ctx->gradient(rect, this->mFirst, this->mLast, this->mHorizontal);
            }

        private:
            const UiBehaviourSwitches& mSwitches;
            std::uint32_t mFirst{};
            std::uint32_t mLast{};
            bool mHorizontal{};
        };
        std::optional<std::string> selectSplash(const MenuSplashState& state, std::uint64_t identity) {
            const auto& entries = state.mTrial ? state.mTrialEntries : state.mRegular;
            constexpr std::size_t MaxActiveRequirements{ 256 };
            if (entries.size() > MaxMenuSplashes || state.mSatisfiedRequirements.size() > MaxActiveRequirements) return {};
            std::unordered_set<std::string_view> active;
            for (const auto& key : state.mSatisfiedRequirements) {
                if (key.empty() || key.size() > MaxSplashRequirementBytes) return {};
                active.insert(key);
            }
            std::mt19937_64 generator(state.mSelectionSeed ^ identity);
            const MenuSplashEntry* selected{};
            std::uint64_t eligible{};
            std::size_t remaining{ ::perlin::ui::engine::detail::MaxSplashListBytes };
            for (const auto& entry : entries) {
                if (entry.mText.empty() || entry.mText.size() > MaxSplashTextBytes
                    || entry.mRequirements.size() > MaxSplashRequirements)
                    continue;
                if (entry.mText.size() > remaining) return {};
                remaining -= entry.mText.size();
                bool matches = true;
                for (const auto& key : entry.mRequirements) {
                    if (key.size() > MaxSplashRequirementBytes || key.empty()) {
                        matches = false;
                        break;
                    }
                    if (key.size() > remaining) return {};
                    remaining -= key.size();
                    matches = matches && active.contains(key);
                }
                if (!matches) continue;
                ++eligible;
                const auto threshold = (std::uint64_t{ 0 } - eligible) % eligible;
                auto sample = generator();
                while (sample < threshold)
                    sample = generator();
                if (sample % eligible == 0) selected = &entry;
            }
            return selected ? std::optional(selected->mText) : std::nullopt;
        }
        std::string splitSentence(std::string text, bool first) {
            if (text.find('\n') != text.npos) return text;
            std::size_t split = text.npos;
            std::size_t skipped{};
            std::size_t best = text.size();
            std::string_view rest{ text };
            while (!rest.empty()) {
                const auto code = takeUtf8(rest);
                if (!code) break;
                const bool ideographic = *code == U'。' || *code == U'！' || *code == U'？';
                if (!ideographic && *code != U'.' && *code != U'!' && *code != U'?') continue;
                const auto start = text.size() - rest.size();
                const auto spaces = rest.find_first_not_of(" \t");
                if (spaces == rest.npos || (!ideographic && !spaces)) continue;
                const auto difference = start > text.size() / 2 ? start - text.size() / 2 : text.size() / 2 - start;
                if (difference < best) {
                    split = start;
                    skipped = spaces;
                    best = difference;
                    if (first) break;
                }
            }
            if (split != text.npos) text.replace(split, skipped, "\n");
            return text;
        }
        class Splash final : public ICustomRenderer {
        public:
            explicit Splash(HudRenderServices services) : mServices(services) {
            }
            void update(float dt, const CustomContext& c) override {
                this->mReady = false;
                const auto* menu = c.mInputs.mHud ? c.mInputs.mHud->mMenu.get() : nullptr;
                if (!menu || !menu->mSplash) return;
                const auto& state = *menu->mSplash;
                if (!this->mSelection && this->mAttempted.lock() != menu->mSplash) {
                    this->mAttempted = menu->mSplash;
                    this->mSelection = selectSplash(
                        state, c.mTree && c.mTree->alive(c.mControl) ? c.mTree->node(c.mControl).mIdentity : c.mControl
                    );
                }
                if (!this->mSelection || !std::isfinite(state.mFontScale) || state.mFontScale <= 0) return;
                if (state.mScreenAnimations && std::isfinite(dt) && dt > 0)
                    this->mTime = std::fmod(this->mTime + dt, std::numbers::pi / 7.2257);
                const auto& sw = this->mServices.mSwitches;
                const auto screen = hudExtent(c);
                const auto base = std::clamp(state.mFontScale, .01F, 256.F);
                const float available = std::max(0.F, screen.x * .95F - base * sw.mSplashWidthInset);
                const auto sine = std::sin(7.2257 * this->mTime);
                this->mScale = base * static_cast<float>(1 + .04 * sine * sine * sine * sine);
                if (!(available > 0)) return;
                auto& fonts = this->mServices.mFonts;
                this->mStyle = { text::FontAccess::font(fonts, state.mFont), 1, sw.mSplashColor, false, text::TextAlign::Center };
                text::TextOptions literal{};
                literal.mLocalize = false;
                text::FontAccess::options(fonts, literal);
                this->mDisplay = *this->mSelection;
                const auto natural = fonts.layout(this->mDisplay, this->mStyle).mSize.x;
                const auto splitLimit = sw.mSplashSplitWidth > 0 ? std::min(available, sw.mSplashSplitWidth) : available;
                if (natural * base > splitLimit) this->mDisplay = splitSentence(this->mDisplay, sw.mSplashFirstSentenceBreak);
                const auto width = fonts.layout(this->mDisplay, this->mStyle).mSize.x;
                if (width > 0) this->mScale = std::min(this->mScale, available / width);
                const auto& offset =
                    this->mDisplay.find('\n') == std::string::npos ? sw.mSplashAnchorOffset : sw.mSplashTwoLineOffset;
                this->mAnchor = c.mRect.mOrigin + c.mRect.mSize * .5F + glm::vec2(offset[0], offset[1]) * base;
                this->mAnchor.x = std::clamp(this->mAnchor.x, 0.F, screen.x * .95F);
                this->mReady = true;
            }
            void draw(DrawContext& draw, const UiRect&) override {
                auto* ctx = dynamic_cast<draw::GeometryContext*>(&draw);
                if (!ctx || !this->mReady) return;
                auto& fonts = this->mServices.mFonts;
                text::TextOptions literal{};
                literal.mLocalize = false;
                text::FontAccess::options(fonts, literal);
                ctx->splashGlyphs(fonts.layout(this->mDisplay, this->mStyle), this->mAnchor, this->mScale);
            }

        private:
            HudRenderServices mServices;
            std::optional<std::string> mSelection{};
            std::weak_ptr<const MenuSplashState> mAttempted{};
            std::string mDisplay{};
            bool mReady{};
            text::TextStyle mStyle{};
            glm::vec2 mAnchor{};
            float mScale{};
            double mTime{};
        };
    } // namespace
    void registerMenuSplash(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("splash_text_renderer", [services] { return std::make_unique<Splash>(services); });
        registry.add("gradient_renderer", [services] { return std::make_unique<Gradient>(services.mSwitches); });
    }
} // namespace perlin::ui::engine::json
