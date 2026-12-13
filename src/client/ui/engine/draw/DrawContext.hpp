#pragma once
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include <cstdint>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>
#include <optional>
#include <span>
#include <string_view>
namespace perlin::ui::engine {
    class DrawContext {
    public:
        virtual ~DrawContext() = default;
        virtual void drawImage(UiTextureHandle texture, const UiRect& rect, glm::vec4 uv, std::uint32_t color) = 0;
        virtual void drawNineSlice(UiTextureHandle texture, const UiRect& rect, const NineSlice& slice, std::uint32_t color) = 0;
        virtual void drawText(std::string_view text, glm::vec2 origin, const text::TextStyle& style) = 0;
        virtual void drawItemIcon(const ItemIconKey& item, const UiRect& rect) = 0;
        virtual void drawRect(const UiRect& rect, std::uint32_t color) = 0;
    };
    struct ControlInfo {
        std::string_view mName{};
        UiRect mRect{};
        float mAlpha{};
    };
    class ControlTreeView {
    public:
        explicit ControlTreeView(std::span<const ControlInfo> controls) : mControls{ controls } {
        }
        [[nodiscard]] std::optional<ControlInfo> find(std::string_view name) const {
            for (const auto& control : this->mControls) {
                if (control.mName == name) return control;
            }
            return std::nullopt;
        }

    private:
        std::span<const ControlInfo> mControls{};
    };
} // namespace perlin::ui::engine
