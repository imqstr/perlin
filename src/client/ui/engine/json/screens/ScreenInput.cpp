#include "client/ui/engine/json/screens/ScreenInput.hpp"
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/anim/AnimationSystem.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/defs/DefValue.hpp"
#include "client/ui/engine/json/input/ButtonMappings.hpp"
#include "client/ui/engine/json/input/FocusNavigation.hpp"
#include "client/ui/engine/json/input/InputHistory.hpp"
#include "client/ui/engine/json/input/InputScene.hpp"
#include "client/ui/engine/json/input/InputWidgets.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
namespace perlin::ui::engine::json {
    ScreenInput::ScreenInput(UiBehaviourSwitches switches)
        : mSwitches(switches), mFocus(switches), mEditor(switches), mWidgets(switches) {
    }
    ScreenInput::Target ScreenInput::Target::from(const ControlTree& tree, ControlIndex id) {
        return tree.alive(id) ? Target{ id, tree.node(id).mIdentity } : Target{};
    }
    ControlIndex ScreenInput::Target::get(const ControlTree& tree) const {
        return tree.alive(this->mIndex) && tree.node(this->mIndex).mIdentity == this->mIdentity ? this->mIndex : NoControl;
    }
    ControlIndex ScreenInput::focusedControl(const ControlTree& tree) const {
        return this->mFocus.current(tree);
    }
    void ScreenInput::queue(Kind kind, std::string_view target, std::uint32_t id) {
        constexpr std::size_t MaxCommands{ 4096 }, MaxName{ 4096 };
        if (this->mQueue.size() < MaxCommands && target.size() <= MaxName)
            this->mQueue.push_back({ kind, std::string(target), id });
    }
    void ScreenInput::treeChanged(bool replacing) {
        auto commands = std::move(this->mQueue);
        *this = ScreenInput(this->mSwitches);
        if (!replacing) this->mQueue = std::move(commands);
    }
    void ScreenInput::connect(ViewCommands& commands) {
        commands.mFocus = [this](std::string_view target) { this->queue(Kind::Focus, target); };
        commands.mOpenKeyboard = [this](std::string_view target) { this->queue(Kind::Keyboard, target); };
        commands.mScrollTo = [this](std::string_view target) { this->queue(Kind::Scroll, target); };
        commands.mAnimationEvent = [this](std::uint32_t id) { this->queue(Kind::Animation, {}, id); };
    }
    ViewRequestBits ScreenInput::focusTransition(InputContext context) {
        return this->mEditor.focus(
            context.mTree, this->focusedControl(context.mTree), context.mLogic, this->mMode.value_or(InputMode::Keyboard)
        );
    }
    ViewRequestBits ScreenInput::apply(InputContext context, ViewRequestBits bits) {
        auto& tree = context.mTree;
        auto commands = std::move(this->mQueue);
        this->mQueue.clear();
        for (const auto& cmd : commands) {
            if (cmd.mKind == Kind::Animation) {
                context.mAnimations.trigger(cmd.mId, context.mFrame.mTimeSeconds);
                continue;
            }
            if (cmd.mKind == Kind::Focus || cmd.mKind == Kind::Keyboard) {
                if (this->mFocus.named(tree, cmd.mTarget) && cmd.mKind == Kind::Keyboard)
                    tree.setBagValue(this->focusedControl(tree), "#keyboard_requested", DefValue(UiValue(true)));
                bits |= this->focusTransition(context);
                if (!context.mLogic.alive() || (bits & (ConsumeQueue | ConsumeDispatch))) break;
                continue;
            }
            context.mLayout.layout(context.mFrame);
            for (ControlIndex id{}; id < tree.capacity(); ++id) {
                if (!tree.alive(id) || tree.node(id).mName != cmd.mTarget) continue;
                tree.setBagValue(id, "#scroll_requested", DefValue(UiValue(true)));
                const auto* target = context.mLayout.result(id);
                if (!target) break;
                for (auto parent = tree.node(id).mParent; tree.alive(parent); parent = tree.node(parent).mParent) {
                    if (tree.node(parent).mType != ControlType::ScrollView) continue;
                    const auto* scroll = context.mLayout.result(parent);
                    if (!scroll) break;
                    auto offset = scroll->mScrollOffset;
                    const auto portName = tree.property(parent, "scroll_view_port");
                    const LayoutResult* port = scroll;
                    if (portName.string()) {
                        for (auto ancestor = id; ancestor != parent; ancestor = tree.node(ancestor).mParent)
                            if (tree.node(ancestor).mName == *portName.string() && context.mLayout.result(ancestor)) {
                                port = context.mLayout.result(ancestor);
                                break;
                            }
                    }
                    for (int axis = 0; axis < 2; ++axis) {
                        const auto difference = target->mRect.mOrigin[axis] - port->mRect.mOrigin[axis];
                        offset[axis] += difference < 0
                                            ? difference
                                            : std::max(0.f, difference + target->mRect.mSize[axis] - port->mRect.mSize[axis]);
                    }
                    context.mLayout.setScrollOffset(parent, offset);
                    break;
                }
                break;
            }
        }
        if (bits & Refocus)
            this->mRefocus = true;
        else {
            const bool stop = bits & StopPointerHeld, start = bits & StartPointerHeld;
            if (stop && (!start || this->mSwitches.mStopHeldWins))
                this->mHeld = {};
            else if (start && this->mLastTarget.get(tree) != NoControl) {
                this->mHeld = this->mLastTarget;
                this->mHeldPointer = this->mLastPointer;
                this->mHeldContact = this->mLastContact;
                this->mNextRepeat = context.mFrame.mTimeSeconds + std::max(.001f, this->mSwitches.mPointerHeldSeconds);
            }
        }
        if (bits & ConsumeQueue) {
            this->mFocus.set(tree, NoControl);
            bits |= this->focusTransition(context);
            this->mRehit = true;
            this->mHeld = {};
            (void)this->cancelCaptures(context);
        }
        return bits;
    }
    bool ScreenInput::prepareScene(InputContext context) {
        const auto cost = context.mTree.capacity() + 1;
        if (cost > this->mBudget) return false;
        this->mBudget -= cost;
        context.mLayout.layout(context.mFrame);
        this->mScene.prepare(context.mTree, context.mLayout, context.mFrame, this->mSwitches);
        const auto pending = this->mEditor.composing();
        if (pending != NoControl
            && (!this->mScene.admits(context.mTree, pending)
                || (pending != this->focusedControl(context.mTree) && !inputFlag(context.mTree, pending, "always_listening"))))
            this->mEditor.cancelPending(context.mTree);
        for (auto it = this->mDown.begin(); it != this->mDown.end();) {
            if (this->mScene.admits(context.mTree, it->second.mTarget.get(context.mTree))) {
                ++it;
                continue;
            }
            this->mWidgets.cancelCapture(context.mTree, context.mLayout, it->first);
            if (this->mHeldContact == it->first) this->mHeld = {};
            it = this->mDown.erase(it);
        }
        return true;
    }
    ViewRequestBits ScreenInput::beginFrame(InputContext context) {
        constexpr std::size_t MaxNodeVisits{ 1U << 20 };
        this->mBudget = MaxNodeVisits;
        this->mEditor.sync(context.mTree);
        if (this->mRefocus) {
            this->mRefocus = false;
            if (this->prepareScene(context)) {
                this->mFocus.refocus(context.mTree, context.mLayout, this->mScene.modal());
            }
        }
        const auto focus = this->focusedControl(context.mTree);
        const bool focusedEdit = context.mTree.alive(focus) && context.mTree.node(focus).mType == ControlType::EditBox;
        if ((focusedEdit || this->mEditor.composing() != NoControl) && this->prepareScene(context) && focusedEdit
            && !this->mScene.admits(context.mTree, focus))
            this->mFocus.set(context.mTree, NoControl);
        return this->focusTransition(context);
    }
    void ScreenInput::releasePending(InputContext context, InputContact contact) {
        this->mDown.erase(contact);
        if (this->mHeldContact == contact) this->mHeld = {};
        this->mWidgets.cancelCapture(context.mTree, context.mLayout, contact);
    }
    ViewRequestBits ScreenInput::cancelCaptures(InputContext context) {
        ViewRequestBits bits{};
        for (const auto& [contact, press] : this->mDown) {
            auto id = press.mTarget.get(context.mTree);
            if (id == NoControl) continue;
            auto event = this->mLastPointer;
            event.mInputMode = contact.mMode;
            if (contact.mMode == InputMode::Touch)
                event.mBag.mValues[fnv1a32Hash("#touch_id")] = static_cast<std::int64_t>(contact.mId);
            bits |= this->interact(context, id, WidgetAction::Cancel, std::move(event), contact);
        }
        this->mDown.clear();
        return bits;
    }
    ViewRequestBits ScreenInput::deactivate(InputContext context) {
        this->mEditor.sync(context.mTree);
        ViewRequestBits bits = this->cancelCaptures(context);
        this->mEditor.cancelPending(context.mTree);
        const auto focused = this->focusedControl(context.mTree);
        if (context.mTree.alive(focused) && context.mTree.node(focused).mType == ControlType::EditBox)
            this->mFocus.set(context.mTree, NoControl);
        bits |= this->focusTransition(context);
        const auto old = this->mHover.get(context.mTree);
        if (old != NoControl && context.mLogic.alive())
            bits |= this->interact(context, old, WidgetAction::Leave, this->mLastPointer);
        this->mHeld = {};
        this->mWidgets.lockedHover(context.mTree, NoControl);
        this->mHover = {};
        this->mLastTap.reset();
        this->mMode.reset();
        if (context.mLogic.alive()) bits |= this->interact(context, NoControl, WidgetAction::Tick, {});
        return bits;
    }
    ViewRequestBits ScreenInput::finishFrame(InputContext context) {
        ViewRequestBits bits{};
        const bool rehit = this->mHasCursor && (this->mCursorMode != InputMode::Touch || this->mRehit);
        if ((rehit || !this->mDown.empty()) && this->prepareScene(context) && rehit) {
            const auto under = this->mScene.hit(context.mTree, context.mLayout, this->mCursor, this->mCursorMode);
            this->mWidgets.lockedHover(context.mTree, this->mCursorMode == InputMode::Touch ? NoControl : under.mLocked);
            if (this->mRehit || under.mTarget != this->mHover.get(context.mTree)) {
                auto event = this->mLastPointer;
                event.mCursor = this->mCursor;
                event.mInputMode = this->mCursorMode;
                bits |= this->hover(context, under.mTarget, event);
            }
            this->mRehit = false;
        }
        if (!context.mLogic.alive() || bits & (ConsumeQueue | ConsumeDispatch)) return bits;
        const auto id = this->mHeld.get(context.mTree);
        if (id != NoControl && inputAvailable(context.mTree, id) && context.mFrame.mTimeSeconds >= this->mNextRepeat) {
            auto event = this->mHeldPointer;
            event.mKind = ScreenEventKind::PointerHeld;
            event.mBag = inputBag(context.mTree, id);
            bits |= context.mLogic.sendEvent(event);
            this->mNextRepeat = context.mFrame.mTimeSeconds + std::max(.001f, this->mSwitches.mPointerHeldSeconds);
        }
        if (!context.mLogic.alive() || bits & (ConsumeQueue | ConsumeDispatch)) return bits;
        return bits | this->interact(context, this->mHover.get(context.mTree), WidgetAction::Tick, this->mLastPointer);
    }
    ViewRequestBits ScreenInput::interact(
        InputContext context, ControlIndex id, WidgetAction action, ScreenEventData event, std::optional<InputContact> contact
    ) {
        if (id != NoControl) {
            auto bag = inputBag(context.mTree, id);
            for (const auto key : { fnv1a32Hash("#touch_id"), fnv1a32Hash("#wheel_x") }) {
                if (auto it = event.mBag.mValues.find(key); it != event.mBag.mValues.end()) bag.mValues[key] = it->second;
            }
            event.mBag = std::move(bag);
        }
        return this->mWidgets.interact(
            context.mTree,
            context.mLayout,
            context.mAnimations,
            id,
            action,
            std::move(event),
            context.mFrame.mTimeSeconds,
            context.mLogic,
            contact
        );
    }
    ViewRequestBits ScreenInput::hover(InputContext context, ControlIndex target, ScreenEventData event) {
        if (target != NoControl && !inputFlag(context.mTree, target, "hover_enabled", true)) target = NoControl;
        auto previous = this->mHover.get(context.mTree);
        if (previous == target) {
            if (context.mTree.alive(target) && context.mTree.node(target).mType == ControlType::SelectionWheel)
                return this->interact(context, target, WidgetAction::Hover, event);
            return 0;
        }
        this->mHover = Target::from(context.mTree, target);
        ViewRequestBits bits{};
        if (previous != NoControl) bits = this->interact(context, previous, WidgetAction::Leave, event);
        if (target != NoControl && context.mLogic.alive() && !(bits & (ConsumeQueue | ConsumeDispatch)))
            bits |= this->interact(context, target, WidgetAction::Hover, event);
        return bits;
    }
    ViewRequestBits ScreenInput::dispatchText(InputContext context, const UiInputEvent& input) {
        auto id = this->focusedControl(context.mTree);
        if (!this->mScene.admits(context.mTree, id) || context.mTree.node(id).mType != ControlType::EditBox) {
            for (ControlIndex i{}; i < context.mTree.capacity(); ++i)
                if (context.mTree.alive(i) && context.mTree.node(i).mType == ControlType::EditBox
                    && inputFlag(context.mTree, i, "always_listening") && this->mScene.admits(context.mTree, i)) {
                    id = i;
                    break;
                }
        }
        if (!this->mScene.admits(context.mTree, id))
            id = this->mScene.modal() == NoControl ? context.mTree.root() : this->mScene.modal();
        ScreenEventData event{ .mKind = ScreenEventKind::Text,
                               .mInputMode = InputMode::Keyboard,
                               .mBag = inputBag(context.mTree, id) };
        if (const auto* commit = std::get_if<TextInput>(&input))
            event.mValue = commit->mText;
        else {
            const auto& composition = std::get<TextComposition>(input);
            event.mValue = composition.mText;
            event.mBag.mValues[fnv1a32Hash("#is_composition")] = true;
            event.mBag.mValues[fnv1a32Hash("#selection_start")] = static_cast<std::int64_t>(composition.mSelectionStart);
            event.mBag.mValues[fnv1a32Hash("#selection_length")] = static_cast<std::int64_t>(composition.mSelectionLength);
        }
        const auto target = Target::from(context.mTree, id);
        const auto bits = context.mLogic.sendEvent(event);
        if (!context.mLogic.alive() || (bits & (ConsumeQueue | ConsumeDispatch)) || target.get(context.mTree) == NoControl)
            return bits;
        return bits | this->mEditor.text(context.mTree, id, input, context.mLogic);
    }
} // namespace perlin::ui::engine::json
