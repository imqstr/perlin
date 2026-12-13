#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/draw/DrawBatch.hpp"
#include "client/ui/engine/draw/DrawContext.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::draw {
    inline constexpr std::size_t MaxScreenQuads{ 262144 };
    class GeometryContext final : public DrawContext {
    public:
        GeometryContext(
            UiServices& services, text::FontSystem& fonts, UiBehaviourSwitches switches, std::size_t limit = MaxScreenQuads
        );
        void drawImage(UiTextureHandle texture, const UiRect& rect, glm::vec4 uv, std::uint32_t color) override;
        void drawNineSlice(UiTextureHandle texture, const UiRect& rect, const NineSlice& slice, std::uint32_t color) override;
        void drawText(std::string_view text, glm::vec2 origin, const text::TextStyle& style) override;
        void drawItemIcon(const ItemIconKey& item, const UiRect& rect) override;
        void drawRect(const UiRect& rect, std::uint32_t color) override;
        void imageSlices(UiTextureHandle texture, const UiRect& rect, glm::vec4 uv, const NineSlice& slice, std::uint32_t color);
        void gradient(const UiRect& rect, std::uint32_t first, std::uint32_t last, bool horizontal);
        void splashGlyphs(const text::TextLayout& layout, glm::vec2 anchor, float scale);
        void glyphs(const text::TextLayout& layout, glm::vec2 origin);
        void material(UiMaterial material) {
            this->mMaterial = material;
        }
        void backendImage(UiTextureId array, std::uint32_t slice, const UiRect& rect, glm::vec4 uv, std::uint32_t color);
        [[nodiscard]] UiMaterial material() const {
            return this->mMaterial;
        }
        void customPass(std::uint32_t id);
        void clear();
        std::vector<DrawPiece> mPieces{};
        std::vector<PassPoint> mPasses{};
        bool mAnimated{};
        std::vector<text::QueuedText>* mItems{};
        bool mReplay{};
        std::size_t mItemCount{};
        float mFrameDelta{};
        std::size_t mRetryCapacity{};

    private:
        UiServices& mServices;
        text::FontSystem& mFonts;
        UiBehaviourSwitches mSwitches{};
        std::size_t mLimit{};
        bool hasRoom();
        UiMaterial mMaterial{};
    };
    class TransientDraw {
    public:
        TransientDraw(UiServices& services, text::FontSystem& fonts, UiBehaviourSwitches switches = {});
        GeometryContext& begin(float delta = 0);
        UiScreenDraw finish();

    private:
        GeometryContext mContext;
        DrawBatch mBatch;
    };
} // namespace perlin::ui::engine::draw
