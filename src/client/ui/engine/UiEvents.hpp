#pragma once
#include "client/ui/engine/UiPreview.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/draw/DrawContext.hpp"
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine {
    enum class UiEventKind : std::uint8_t {
        ScreenDrawn,
        ControlTree,
        RewriteText,
        TextPlacement,
        HotbarSelected,
        Crosshair,
        HoverBox,
        MobEffects,
        FlyingItems,
        Coordinates,
        DisplayCoordinates
    };
    struct ScreenInfo {
        UiScreenId mId{};
        std::string_view mName{};
    };
    struct FlyingItem {
        ItemIconKey mItem{};
        glm::vec2 mStart{};
        glm::vec2 mEnd{};
        float mProgress{};
    };
    enum class HudControlRole {
        HotbarSelection,
        Coordinates,
        Crosshair,
        HoverBox,
        MobEffects,
        FlyingItems
    };
    struct HudUiSettings {
        std::map<std::string, float, std::less<>> mControlAlpha{};
        std::map<std::string, HudControlRole, std::less<>> mControlRoles{};
        glm::ivec3 mCoordinates{};
        std::vector<FlyingItem> mFlyingItems{};
    };
    class IUiEventSink {
    public:
        virtual ~IUiEventSink() = default;
        [[nodiscard]] virtual bool wants(UiEventKind kind) const = 0;
        virtual void screenDrawn(const ScreenInfo& screen, DrawContext& draw) = 0;
        virtual void controlTree(const ScreenInfo& screen, const ControlTreeView& tree, DrawContext& draw) = 0;
        virtual void rewriteText(const ScreenInfo& screen, std::string_view control, std::string& text) = 0;
        virtual void textPlacement(const ScreenInfo& screen, std::string_view control, UiRect& rect) = 0;
        virtual void hotbarSelected(DrawContext& draw, UiTextureHandle& texture, UiRect& rect, bool& cancel) = 0;
        virtual void crosshair(DrawContext& draw, const UiRect& rect, bool& cancel) = 0;
        virtual void hoverBox(DrawContext& draw, const UiRect& rect, std::string_view text, bool& cancel) = 0;
        virtual void mobEffects(DrawContext& draw, const UiRect& rect, std::span<const HudEffect> effects, bool& cancel) = 0;
        virtual void flyingItems(DrawContext& draw, std::span<const FlyingItem> items, bool& cancel) = 0;
        virtual void coordinates(glm::ivec3& position) = 0;
        virtual void displayCoordinates(bool& display) = 0;
    };
} // namespace perlin::ui::engine
