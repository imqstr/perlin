#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/input/InputHistory.hpp"
#include <cstdint>
#include <functional>
#include <glm/vec2.hpp>
#include <map>
#include <optional>
#include <string>
#include <vector>
namespace perlin::ui::engine::json {
    class ControlTree;
    class LayoutEngine;
    class AnimationSystem;
    enum class WidgetAction {
        Hover,
        Leave,
        Press,
        Drag,
        Release,
        Cancel,
        Wheel,
        Direction,
        Tick
    };
    class InputWidgets {
    public:
        explicit InputWidgets(UiBehaviourSwitches switches = {});
        ViewRequestBits interact(
            ControlTree& tree, LayoutEngine& layout, AnimationSystem& animations, ControlIndex target, WidgetAction action,
            ScreenEventData base, double now, IScreenLogic& logic, std::optional<InputContact> contact = {}
        );

        void lockedHover(ControlTree& tree, ControlIndex target);
        void cancelCapture(ControlTree& tree, LayoutEngine& layout, InputContact contact);

    private:
        struct Ref {
            ControlIndex mId{ NoControl };
            std::uint64_t mIdentity{};
        };
        struct Capture {
            Ref mOwner{};
            Ref mPart{};
            Ref mScroll{};
            glm::vec2 mStart{};
            glm::vec2 mOffset{};
            InputContact mContact{};
            std::uint32_t mFrom{};
            double mNext{};
            int mStep{};
            bool mScrollDrag{};
            bool mThumb{};
            bool mScrollTrack{};
        };
        struct State {
            std::uint64_t mIdentity{};
            int mVisual{ -1 };
            glm::vec2 mScrollRequest{};
            glm::vec2 mScrollObserved{};
            glm::vec2 mExtent{ -1.f, -1.f };
            bool mHasScroll{};
        };
        UiBehaviourSwitches mSwitches{};
        const ControlTree* mTree{};
        std::uint64_t mGeneration{};
        std::vector<ControlIndex> mWidgets{};
        std::map<std::string, std::vector<ControlIndex>, std::less<>> mRadios{};
        std::vector<State> mStates{};
        Ref mHover{};
        Ref mTooltip{};
        Ref mLockedHover{};
        Capture mCapture{};
        void sync(ControlTree& tree);
        void paint(ControlTree& tree, ControlIndex id, bool force = false);
        void setHover(ControlTree& tree, ControlIndex id);
        void setTooltip(ControlTree& tree, LayoutEngine& layout, ControlIndex id);
        void scroll(ControlTree& tree, LayoutEngine& layout, ControlIndex id, glm::vec2 offset);
        glm::vec2 offset(const ControlTree& tree, const LayoutEngine& layout, ControlIndex id);
        bool toggle(ControlTree& tree, ControlIndex id, int direction, ControlIndex& selected);
        ViewRequestBits slider(
            ControlTree& tree, LayoutEngine& layout, ControlIndex id, ScreenEventData base, int relative, bool finish,
            IScreenLogic& logic
        );
        ViewRequestBits wheel(
            ControlTree& tree, LayoutEngine& layout, ControlIndex id, ScreenEventData base, int direction, WidgetAction action,
            IScreenLogic& logic
        );
    };
} // namespace perlin::ui::engine::json
