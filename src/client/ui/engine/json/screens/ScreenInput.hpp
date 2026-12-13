#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/anim/AnimationSystem.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/input/EditBoxInput.hpp"
#include "client/ui/engine/json/input/FocusNavigation.hpp"
#include "client/ui/engine/json/input/InputHistory.hpp"
#include "client/ui/engine/json/input/InputScene.hpp"
#include "client/ui/engine/json/input/InputWidgets.hpp"
#include "client/ui/engine/json/input/SlotCapture.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/json/screens/ScreenStack.hpp"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace perlin::ui::engine::json {
    struct InputContext {
        ControlTree& mTree;
        LayoutEngine& mLayout;
        AnimationSystem& mAnimations;
        IScreenLogic& mLogic;
        const ScreenPolicy& mPolicy;
        const UiFrameInputs& mFrame;
    };
    class ScreenInput {
    public:
        explicit ScreenInput(UiBehaviourSwitches switches = {});
        void connect(ViewCommands& commands);
        void restoreFocus(ControlTree& tree, ControlIndex id) {
            if (tree.alive(id)) this->mFocus.restoreSelection(tree, id);
        }
        void treeChanged(bool replacing);
        ViewRequestBits apply(InputContext context, ViewRequestBits bits);
        void releasePending(InputContext context, InputContact contact);
        ViewRequestBits beginFrame(InputContext context);
        ViewRequestBits deactivate(InputContext context);
        ViewRequestBits finishFrame(InputContext context);
        ViewRequestBits dispatch(const UiInputEvent& input, InputContext context, ButtonState previous);
        [[nodiscard]] ControlIndex focusedControl(const ControlTree& tree) const;

    private:
        enum class Kind {
            Focus,
            Keyboard,
            Scroll,
            Animation
        };
        struct Command {
            Kind mKind{};
            std::string mTarget{};
            std::uint32_t mId{};
        };
        struct Target {
            ControlIndex mIndex{ NoControl };
            std::uint64_t mIdentity{};
            static Target from(const ControlTree& tree, ControlIndex id);
            [[nodiscard]] ControlIndex get(const ControlTree& tree) const;
            bool operator==(const Target&) const = default;
        };
        using Contact = InputContact;
        struct Press {
            Target mTarget{};
            glm::vec2 mOrigin{};
            bool mDragged{};
            bool mDouble{};
            std::optional<SlotCapture> mSlot{};
        };
        struct Tap {
            Contact mContact{};
            Target mTarget{};
            double mAt{};
        };
        UiBehaviourSwitches mSwitches{};
        FocusNavigation mFocus;
        EditBoxInput mEditor;
        InputWidgets mWidgets;
        InputScene mScene{};
        std::vector<Command> mQueue{};
        std::map<Contact, Press> mDown{};
        std::optional<Tap> mLastTap{};
        std::optional<InputMode> mMode{};
        Target mHover{};
        Target mLastTarget{};
        Target mHeld{};
        ScreenEventData mLastPointer{};
        ScreenEventData mHeldPointer{};
        Contact mLastContact{};
        Contact mHeldContact{};
        double mNextRepeat{};
        glm::vec2 mCursor{};
        bool mRefocus{};
        bool mRehit{};
        bool mHasCursor{};
        InputMode mCursorMode{ InputMode::Mouse };
        std::size_t mBudget{};
        void queue(Kind kind, std::string_view target, std::uint32_t id = 0);
        ViewRequestBits dispatchText(InputContext context, const UiInputEvent& input);
        ViewRequestBits hover(InputContext context, ControlIndex target, ScreenEventData event);
        ViewRequestBits interact(
            InputContext context, ControlIndex target, WidgetAction action, ScreenEventData event,
            std::optional<InputContact> contact = {}
        );
        ViewRequestBits
        button(InputContext context, ControlIndex hit, Contact contact, ScreenEventData event, bool pointer, bool cancel);
        ViewRequestBits cancelCaptures(InputContext context);
        bool prepareScene(InputContext context);
        ViewRequestBits focusTransition(InputContext context);
    };
} // namespace perlin::ui::engine::json
