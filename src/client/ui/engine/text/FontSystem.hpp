#pragma once
#include "client/ui/engine/backend/IUiRenderBackend.hpp"
#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::content {
    struct FontData;
} // namespace perlin::ui::engine::content
namespace perlin::ui::engine {
    class IUiAssets;
    class IUiJobs;
} // namespace perlin::ui::engine
namespace perlin::ui::engine::text {
    enum class FontId : std::uint32_t {
    };
    enum class TextAlign : std::uint8_t {
        Left,
        Center,
        Right
    };
    struct TextStyle {
        FontId mFont{};
        float mSize{};
        std::uint32_t mColor{};
        bool mShadow{};
        TextAlign mAlign{};
        float mWrapWidth{};
        float mLinePadding{};
    };
    struct TextLayout;
    class FontSystem {
    public:
        FontSystem(IUiAssets& assets, IUiJobs& jobs, IUiRenderBackend& backend);
        [[nodiscard]] const TextLayout& layout(std::string_view text, const TextStyle& style);
        void emit(const TextLayout& layout, glm::vec2 origin, std::uint16_t clip, std::vector<UiQuad>& out);
        void onFontsChanged(std::shared_ptr<const content::FontData> fonts);

    private:
        friend struct FontAccess;
        struct State;
        struct ReleaseState {
            void operator()(State* state) const noexcept;
        };
        std::unique_ptr<State, ReleaseState> mState{};
    };
} // namespace perlin::ui::engine::text
