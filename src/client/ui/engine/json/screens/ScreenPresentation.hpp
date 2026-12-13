#pragma once
#include "client/ui/engine/UiEvents.hpp"
#include "client/ui/engine/UiServices.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/draw/GeometryContext.hpp"
#include "client/ui/engine/draw/ScreenDraw.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include <cstdint>
#include <glm/vec2.hpp>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace perlin::ui::engine::json {
    class ScreenPresentation final : public draw::DrawOverrides {
    public:
        ScreenPresentation(
            ControlTree& tree, LayoutEngine& layout, UiServices& services, CustomRendererRegistry& registry,
            UiBehaviourSwitches switches
        );
        void prepare(const ScreenInfo& screen, const UiFrameInputs& frame, bool drawn);
        void relayout(const ScreenInfo& screen, const UiFrameInputs& frame);
        void controls(const ScreenInfo& screen, const UiFrameInputs& frame, draw::GeometryContext* transient);
        void finish(const ScreenInfo& screen, draw::GeometryContext& transient);
        std::vector<std::uint32_t> takeEvents();
        float alpha(ControlIndex id) const override;
        std::optional<std::string_view> label(ControlIndex id) const override;
        UiRect placement(ControlIndex id, const UiRect& original) const override;
        bool image(ControlIndex id, UiTextureInfo& info, UiRect& rect) const override;
        void custom(ControlIndex id, draw::GeometryContext& draw, const UiRect& rect) override;

    private:
        struct Slot {
            std::uint64_t mIdentity{};
            float mAlpha{ 1.f };
            float mEffective{ 1.f };
            bool mShown{};
            std::optional<HudControlRole> mRole{};
            std::optional<std::string> mSource{}, mDisplay{};
            bool mRewriting{};
            std::optional<UiRect> mMeasuredRect{};
            std::optional<UiRect> mPlacement{}, mOriginalPlacement{};
            bool mLabelChanged{};
            std::optional<UiTextureHandle> mImage{};
            std::optional<UiRect> mImageRect{};
            bool mCancelled{};
            std::string mRenderer{};
            std::unique_ptr<ICustomRenderer> mCustom{};
        };
        ControlTree& mTree;
        LayoutEngine& mLayout;
        UiServices& mServices;
        CustomRendererRegistry& mRegistry;
        UiBehaviourSwitches mSwitches{};
        std::vector<Slot> mSlots{};
        std::vector<std::uint32_t> mScreenEvents{};
        glm::uvec2 mExtent{};
        float mGuiScale{};
        bool mFrameChanged{};
        bool mHasPresentationControls{};
        void rewrite(ControlIndex id, const ScreenInfo& screen, std::string source, bool enabled);
        void labels(ControlIndex id, const ScreenInfo& screen, const UiFrameInputs& frame, bool drawn);
        void event(ControlIndex id, const UiFrameInputs& frame, draw::GeometryContext& draw, const UiRect& rect);
    };
} // namespace perlin::ui::engine::json
