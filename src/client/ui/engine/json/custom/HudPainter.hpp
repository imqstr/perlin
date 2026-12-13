#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include "client/ui/engine/draw/DrawContext.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::json {
    inline constexpr std::size_t MaxHudEffectRecords{ 256 };
    class InputHistory;
    struct HudRenderServices {
        UiServices& mUi;
        text::FontSystem& mFonts;
        const UiBehaviourSwitches& mSwitches;
        const InputHistory* mInput{};
    };
    struct HudCommand {
        enum class Kind {
            Image,
            Rect,
            NineSlice,
            Backend,
            Text
        };
        Kind mKind{};
        UiRect mRect{};
        glm::vec4 mUv{ 0, 0, 1, 1 };
        std::uint32_t mColor{ 0xffffffffu };
        UiTextureHandle mTexture{};
        UiTextureId mBackend{};
        NineSlice mSlice{};
        UiMaterial mMaterial{ UiMaterial::Premultiplied };
        std::size_t mCaptionIndex{};
    };
    class HudPainter : public ICustomRenderer {
    public:
        explicit HudPainter(HudRenderServices services) : mServices{ services } {
        }
        void update(float dt, const CustomContext& context) final;
        void draw(DrawContext& draw, const UiRect& rect) final;

    protected:
        virtual void paint(const CustomContext& context, float dt) = 0;
        [[nodiscard]] UiTextureInfo texture(std::string_view path) const;
        void image(
            UiTextureHandle texture, UiRect rect, glm::vec4 uv = { 0, 0, 1, 1 }, std::uint32_t color = 0xffffffffu,
            UiMaterial material = UiMaterial::Premultiplied
        );
        void fill(UiRect rect, std::uint32_t color);
        void nine(UiTextureHandle texture, UiRect rect, const NineSlice& slice, std::uint32_t color = 0xffffffffu);
        void mask(UiTextureId texture, UiRect rect, std::uint32_t color = 0xffffffffu);
        void caption(std::string text, glm::vec2 pos, const text::TextStyle& style, const text::TextLayout& layout);
        HudRenderServices mServices;
        std::vector<HudCommand> mCommands{};

    private:
        struct Caption {
            std::string mText{};
            text::TextStyle mStyle{};
            text::TextLayout mLayout{};
        };
        std::vector<Caption> mCaptions{};
    };
    [[nodiscard]] bool hudFlag(const CustomContext& c, std::string_view key, bool fallback = false);
    [[nodiscard]] float hudNumber(const CustomContext& c, std::string_view key, float fallback = 0.f);
    [[nodiscard]] std::string hudString(const CustomContext& c, std::string_view key, std::string_view fallback = {});
    [[nodiscard]] glm::vec4 hudColor(const CustomContext& c, std::string_view key, glm::vec4 fallback);
    [[nodiscard]] glm::vec2 hudExtent(const CustomContext& c);
    [[nodiscard]] bool creativeLike(const HudPresentationState& state);
    [[nodiscard]] bool isJumpBarVisible(const HudState& hud, bool replaced);
    [[nodiscard]] bool isDashBarVisible(const HudState& hud, bool replaced);
} // namespace perlin::ui::engine::json
