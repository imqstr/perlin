#include "client/ui/engine/json/custom/MenuCredits.hpp"
#include "client/ui/engine/MenuState.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/json/custom/MenuStyle.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/vec2.hpp>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    namespace {
        constexpr std::size_t MaxBlocks{ 2048 };
        constexpr std::size_t MaxRollBytes{ 1024 * 1024 };
        std::string creditText(std::string_view input, std::string_view name) {
            constexpr std::string_view Marker{ "PLAYER_NAME" };
            constexpr std::size_t MaxBlockBytes{ 4096 };
            input = input.substr(0, MaxBlockBytes);
            std::string result;
            while (!input.empty() && result.size() < MaxBlockBytes) {
                auto pos = input.find(Marker);
                result += input.substr(0, std::min(pos, MaxBlockBytes - result.size()));
                if (pos == input.npos) break;
                result += name.substr(0, MaxBlockBytes - result.size());
                input.remove_prefix(pos + Marker.size());
            }
            return result;
        }
        struct RollEntry {
            std::string mText{};
            std::string mImage{};
            glm::vec2 mSize{};
            float mY{};
            std::uint32_t mColor{};
            bool mCenter{};
        };
        class Credits final : public HudPainter {
        public:
            using HudPainter::HudPainter;

        private:
            std::shared_ptr<const MenuCredits> mSource{};
            std::string mPlayer{};
            bool mPoem{};
            bool mEdu{};
            float mWidth{};
            text::FontId mFont{};
            float mFontSize{};
            std::uint64_t mGeneration{};
            float mHeight{};
            double mTravel{};
            bool mEnded{};
            std::vector<RollEntry> mEntries{};
            void rebuild(const MenuCredits& source, text::TextStyle style) {
                this->mHeight = 0;
                this->mEntries.clear();
                std::size_t budget = MaxRollBytes;
                const auto append = [&](const MenuCreditBlock& block) {
                    if (this->mEntries.size() >= MaxBlocks || !budget) return;
                    RollEntry entry;
                    entry.mImage = block.mImage.substr(0, 256);
                    entry.mText = creditText(block.mText, this->mPlayer);
                    if (entry.mText.size() > budget) return;
                    budget -= entry.mText.size();
                    style.mColor = block.mColor;
                    entry.mColor = style.mColor;
                    entry.mCenter = block.mCentered;
                    entry.mSize =
                        entry.mImage.empty() ? this->mServices.mFonts.layout(entry.mText, style).mSize : block.mImageSize;
                    if (!std::isfinite(entry.mSize.x) || !std::isfinite(entry.mSize.y)) return;
                    entry.mSize = glm::clamp(entry.mSize, glm::vec2{}, glm::vec2{ 4096.f });
                    entry.mY = this->mHeight;
                    this->mHeight +=
                        entry.mSize.y + (std::isfinite(block.mGapAfter) ? std::clamp(block.mGapAfter, 0.f, 4096.f) : 0.f);
                    this->mEntries.push_back(std::move(entry));
                };
                const auto group = [&](const std::vector<MenuCreditBlock>& blocks) {
                    for (std::size_t i{}; i < std::min(MaxBlocks, blocks.size()) && this->mEntries.size() < MaxBlocks && budget;
                         ++i)
                        append(blocks[i]);
                };
                if (this->mPoem) group(source.mPoem);
                append({ .mImage = this->mEdu ? "textures/ui/title_edu" : "textures/ui/title", .mImageSize = source.mTitleSize });
                group(source.mCredits);
                group(source.mQuote);
            }
            void paint(const CustomContext& c, float dt) override {
                auto menu = menuState(c);
                if (!menu || !menu->mCredits || !c.mTransient) return;
                auto style = menuStyle(c, this->mServices.mFonts);
                style.mWrapWidth = std::max(0.f, c.mRect.mSize.x);
                auto name = hudString(c, "#player_name", "PLAYER_NAME").substr(0, 256);
                const bool poem = hudFlag(c, "#show_end_poem"), edu = hudFlag(c, "#show_edu_icon");
                auto generation = text::FontAccess::generation(this->mServices.mFonts);
                if (this->mSource != menu->mCredits || this->mWidth != style.mWrapWidth || this->mPlayer != name
                    || this->mPoem != poem || this->mEdu != edu || this->mFont != style.mFont || this->mFontSize != style.mSize
                    || this->mGeneration != generation) {
                    if (this->mSource != menu->mCredits) {
                        this->mTravel = 0;
                        this->mEnded = false;
                    }
                    this->mSource = menu->mCredits;
                    this->mWidth = style.mWrapWidth;
                    this->mPlayer = std::move(name);
                    this->mPoem = poem;
                    this->mEdu = edu;
                    this->mFont = style.mFont;
                    this->mFontSize = style.mSize;
                    this->mGeneration = generation;
                    this->rebuild(*this->mSource, style);
                }
                if (this->mEnded) return;
                constexpr double Speed{ 20. };
                this->mTravel += Speed * dt;
                const auto offset = c.mRect.mSize.y - this->mTravel;
                if (offset + this->mHeight <= 0) {
                    this->mEnded = true;
                    const auto event = hudString(c, "end_event");
                    if (!event.empty() && c.mScreenEvents) c.mScreenEvents->push_back(perlin::ui::engine::fnv1a32Hash(event));
                    return;
                }
                for (const auto& entry : this->mEntries) {
                    const auto top = static_cast<float>(offset) + entry.mY;
                    if (top >= c.mRect.mSize.y) break;
                    if (top + entry.mSize.y <= 0) continue;
                    const glm::vec2 pos =
                        c.mRect.mOrigin + glm::vec2{ entry.mCenter ? (c.mRect.mSize.x - entry.mSize.x) * .5f : 0.f, top };
                    if (entry.mImage.empty()) {
                        style.mColor = entry.mColor;
                        this->caption(entry.mText, pos, style, this->mServices.mFonts.layout(entry.mText, style));
                    } else {
                        auto image = this->texture(entry.mImage);
                        if (image.mStatus == UiAssetStatus::Ready)
                            this->image(image.mHandle, { pos, entry.mSize }, { 0, 0, 1, 1 }, entry.mColor);
                    }
                }
            }
        };
    } // namespace
    void registerMenuCredits(CustomRendererRegistry& registry, HudRenderServices services) {
        registry.add("credits_renderer", [services] { return std::make_unique<Credits>(services); });
    }
} // namespace perlin::ui::engine::json
