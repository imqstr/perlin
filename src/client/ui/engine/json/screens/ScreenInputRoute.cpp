#include "client/ui/engine/json/screens/ScreenInput.hpp"

#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/bindings/IScreenLogic.hpp"
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/defs/ControlDef.hpp"
#include "client/ui/engine/json/input/ButtonMappings.hpp"
#include "client/ui/engine/json/input/FocusNavigation.hpp"
#include "client/ui/engine/json/input/InputScene.hpp"
#include "client/ui/engine/json/input/InputWidgets.hpp"
#include "client/ui/engine/json/input/SlotCapture.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include "client/ui/engine/json/screens/ScreenStack.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <optional>
#include <string>
#include <type_traits>
#include <variant>
namespace perlin::ui::engine::json {
    namespace {
        bool stopped(ViewRequestBits bits, const IScreenLogic& logic) {
            return (bits & (ConsumeQueue | ConsumeDispatch)) != 0 || !logic.alive();
        }
        bool finiteCursor(glm::vec2 position) {
            return std::isfinite(position.x) && std::isfinite(position.y);
        }
        bool activation(std::uint32_t id) {
            return id == fnv1a32Hash("button.menu_select") || id == fnv1a32Hash("button.menu_ok")
                   || id == fnv1a32Hash("button.select");
        }
    } // namespace
    ViewRequestBits ScreenInput::button(
        InputContext context, ControlIndex hit, Contact contact, ScreenEventData event, bool pointer, bool cancel
    ) {
        auto& tree = context.mTree;
        const bool down = event.mState == ButtonState::Down;
        auto found = this->mDown.find(contact);
        const bool newCapture = down && found == this->mDown.end();
        if (newCapture) {
            constexpr std::size_t MaxContacts{ 128 };
            if (this->mDown.size() >= MaxContacts || !tree.alive(hit)) return 0;
            const auto dest = Target::from(tree, hit);
            const auto now = context.mFrame.mTimeSeconds;
            const bool twice = this->mLastTap && this->mLastTap->mContact == contact && this->mLastTap->mTarget == dest
                               && now >= this->mLastTap->mAt
                               && now - this->mLastTap->mAt <= std::max(0.f, this->mSwitches.mDoublePressSeconds);
            found = this->mDown.emplace(contact, Press{ dest, event.mCursor, false, twice, SlotCapture::press(tree, hit) }).first;
        }
        const bool captured = found != this->mDown.end();
        const Press empty{};
        const auto& press = captured ? found->second : empty;
        const bool doublePress = press.mDouble;
        const auto target = captured && (pointer || !down) ? press.mTarget.get(tree) : hit;
        const auto distance = event.mCursor - press.mOrigin;
        const auto threshold = std::max(0.f, this->mSwitches.mTouchDragThreshold);
        const bool traveled =
            contact.mMode == InputMode::Touch && std::hypot(distance.x, distance.y) >= threshold && distance != glm::vec2{};
        if (!down && this->mHeldContact == contact) this->mHeld = {};
        event.mInteracted = !down && captured && hit == target && !cancel && !press.mDragged && !traveled;
        std::optional<PropertyBag> slotRelease;
        if (!down && captured && press.mSlot && !cancel && this->mScene.admits(tree, target)) {
            auto destination = hit;
            if (!pointer && contact.mMode == InputMode::Gamepad && context.mPolicy.mGamepadCursor && this->mHasCursor
                && activation(event.mId))
                destination = this->mScene.hit(tree, context.mLayout, event.mCursor, contact.mMode).mTarget;
            slotRelease = press.mSlot->release(tree, target, destination);
            if (slotRelease && contact.mMode == InputMode::Touch)
                slotRelease->mValues[fnv1a32Hash("#touch_id")] = static_cast<std::int64_t>(contact.mId);
        }
        if (!down && captured) {
            if (event.mInteracted && !press.mDouble)
                this->mLastTap = Tap{ contact, press.mTarget, context.mFrame.mTimeSeconds };
            else
                this->mLastTap.reset();
            this->mDown.erase(found);
        }
        if (!tree.alive(target) || !this->mScene.admits(tree, target)) return 0;
        if ((newCapture && event.mPreviousState != ButtonState::Down) || event.mInteracted) {
            for (auto owner = target; tree.alive(owner); owner = tree.node(owner).mParent) {
                if (!tree.component<SoundComponent>(owner)) continue;
                context.mAnimations.sound(
                    owner, down ? "press" : "release", event.mId, context.mFrame.mTimeSeconds, contact.mMode
                );
                break;
            }
        }
        event.mBag = inputBag(tree, target);
        if (contact.mMode == InputMode::Touch)
            event.mBag.mValues[fnv1a32Hash("#touch_id")] = static_cast<std::int64_t>(contact.mId);
        if (pointer) {
            this->mLastPointer = event;
            this->mLastContact = contact;
            this->mLastTarget = Target::from(tree, target);
        }
        ViewRequestBits bits{};
        const auto old = this->focusedControl(tree);
        const bool retains =
            tree.alive(old) && tree.node(old).mType == ControlType::EditBox && !inputFlag(tree, old, "can_be_deselected", true);
        if (!retains && pointer && newCapture && (target != tree.root() || tree.node(target).mType == ControlType::EditBox)) {
            this->mFocus.set(tree, target);
            bits |= this->focusTransition(context);
            if (stopped(bits, context.mLogic)) return bits;
        }
        if (pointer || activation(event.mId)) {
            if (!down || newCapture)
                bits |= this->interact(
                    context,
                    target,
                    cancel ? WidgetAction::Cancel : (down ? WidgetAction::Press : WidgetAction::Release),
                    event,
                    contact
                );
            if (cancel || stopped(bits, context.mLogic)) return bits;
        }
        if (!pointer && down) {
            const auto direction = FocusNavigation::direction(event.mId);
            if (!direction.empty()) {
                auto arrow = event;
                arrow.mValue = std::string(direction);
                bits |= this->interact(context, target, WidgetAction::Direction, arrow);
                if (stopped(bits, context.mLogic)) return bits;
                const auto type = tree.node(target).mType;
                const bool widgetHandles =
                    type == ControlType::Slider || type == ControlType::SelectionWheel
                    || (type == ControlType::Toggle && inputFlag(tree, target, "enable_directional_toggling"));
                if (!widgetHandles && this->mFocus.move(tree, context.mLayout, event.mId, this->mScene.modal())) {
                    bits |= this->focusTransition(context);
                    if (stopped(bits, context.mLogic)) return bits;
                    arrow.mKind = ScreenEventKind::FocusMove;
                    arrow.mBag = inputBag(tree, this->focusedControl(tree));
                    bits |= context.mLogic.sendEvent(arrow);
                    if (stopped(bits, context.mLogic)) return bits;
                }
            }
        }
        auto mapped = routeButton(
            tree,
            this->mScene,
            target,
            this->focusedControl(tree),
            event,
            doublePress,
            context.mPolicy.mModal,
            context.mLogic,
            this->mSwitches,
            this->mBudget,
            slotRelease ? &*slotRelease : nullptr
        );
        bits |= mapped.mBits;
        if (!mapped.mMatched && !stopped(bits, context.mLogic)) {
            event.mKind = pointer ? ScreenEventKind::RawInput : ScreenEventKind::Button;
            bits |= context.mLogic.sendEvent(event);
        }
        return bits;
    }
    ViewRequestBits ScreenInput::dispatch(const UiInputEvent& input, InputContext context, ButtonState previous) {
        auto& tree = context.mTree;
        if (!context.mLogic.alive() || !tree.alive(tree.root())) return 0;
        const auto mode = std::visit(
            [](const auto& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, MappedButton>) return value.mMode;
                if constexpr (std::is_same_v<T, TextInput> || std::is_same_v<T, TextComposition>) return InputMode::Keyboard;
                if constexpr (std::is_same_v<T, TouchPoint>) return InputMode::Touch;
                if constexpr (std::is_same_v<T, GamepadCursor>) return InputMode::Gamepad;
                return InputMode::Mouse;
            },
            input
        );
        ViewRequestBits bits{};
        if (this->mMode && *this->mMode != mode) {
            const auto id = this->focusedControl(tree);
            const ScreenEventData changed{ .mKind = ScreenEventKind::InputModeChanged,
                                           .mInputMode = mode,
                                           .mValue = static_cast<std::int64_t>(*this->mMode),
                                           .mBag = inputBag(tree, id == NoControl ? tree.root() : id) };
            bits = context.mLogic.sendEvent(changed);
        }
        this->mMode = mode;
        if (stopped(bits, context.mLogic)) return bits;
        if (!this->prepareScene(context)) return bits | this->cancelCaptures(context);
        if (std::holds_alternative<TextInput>(input) || std::holds_alternative<TextComposition>(input))
            return bits | this->dispatchText(context, input);
        ScreenEventData event{
            .mKind = ScreenEventKind::RawInput, .mPreviousState = previous, .mCursor = this->mCursor, .mInputMode = mode
        };
        if (const auto* key = std::get_if<MappedButton>(&input)) {
            auto focus = this->focusedControl(tree);
            if (!this->mScene.admits(tree, focus)) {
                this->mFocus.refocus(tree, context.mLayout, this->mScene.modal());
                bits |= this->focusTransition(context);
                if (stopped(bits, context.mLogic)) return bits;
                focus = this->focusedControl(tree);
            }
            auto target = this->mScene.admits(tree, focus) ? focus : tree.root();
            if (mode == InputMode::Gamepad && context.mPolicy.mGamepadCursor && this->mHasCursor && activation(key->mId)) {
                const auto hit = this->mScene.hit(tree, context.mLayout, this->mCursor, mode).mTarget;
                if (hit != NoControl) {
                    target = hit;
                    if (key->mState == ButtonState::Down) {
                        this->mFocus.set(tree, hit);
                        bits |= this->focusTransition(context);
                        if (stopped(bits, context.mLogic)) return bits;
                    }
                }
            }
            if (tree.alive(target) && tree.node(target).mType == ControlType::EditBox) {
                if (auto command = editCommand(key->mId)) {
                    if (key->mState == ButtonState::Down) bits |= this->mEditor.key(tree, target, *command, context.mLogic, mode);
                    return bits;
                }
            }
            event.mId = key->mId;
            event.mFromButtonId = key->mId;
            event.mState = key->mState;
            return bits | this->button(context, target, { mode, key->mId, true }, event, false, false);
        }
        Contact contact{ mode, 0 };
        bool pressed{}, cancel{}, drag{};
        std::visit(
            [&](const auto& value) {
                using T = std::decay_t<decltype(value)>;
                if constexpr (std::is_same_v<T, GamepadCursor>) {
                    event.mCursor =
                        FocusNavigation::cursor(value, context.mFrame, context.mPolicy, this->mCursor, this->mSwitches);
                } else if constexpr (
                    std::is_same_v<T, PointerMove> || std::is_same_v<T, PointerButton> || std::is_same_v<T, PointerWheel>
                    || std::is_same_v<T, TouchPoint>
                ) {
                    event.mCursor = value.mPosition;
                    if constexpr (std::is_same_v<T, PointerButton>) {
                        pressed = true;
                        contact.mId = value.mButton;
                        event.mState = value.mState;
                        event.mId = value.mButton == 0 && this->mSwitches.mPrimaryPointerUsesMenuSelect
                                        ? fnv1a32Hash("button.menu_select")
                                        : value.mButton;
                    } else if constexpr (std::is_same_v<T, TouchPoint>) {
                        contact.mId = value.mId;
                        event.mId = this->mSwitches.mPrimaryPointerUsesMenuSelect ? fnv1a32Hash("button.menu_select") : 0;
                        pressed = value.mPhase != TouchPhase::Move;
                        drag = !pressed;
                        cancel = value.mPhase == TouchPhase::Cancel;
                        event.mState = value.mPhase == TouchPhase::Begin ? ButtonState::Down : ButtonState::Up;
                    } else if constexpr (std::is_same_v<T, PointerMove>)
                        drag = true;
                }
            },
            input
        );
        if (!finiteCursor(event.mCursor)) return bits;
        if (const auto* analog = std::get_if<GamepadCursor>(&input); analog && !context.mPolicy.mGamepadCursor) {
            const auto focus = this->focusedControl(tree);
            const auto* box = context.mLayout.result(focus);
            if (box && tree.alive(focus) && tree.node(focus).mType == ControlType::SelectionWheel
                && finiteCursor(analog->mDeflection)) {
                event.mCursor = box->mRect.mOrigin + box->mRect.mSize * .5f * (glm::vec2(1) + analog->mDeflection);
                bits |= this->interact(context, focus, WidgetAction::Hover, event);
            }
            return bits;
        }
        this->mHasCursor = true;
        this->mCursor = event.mCursor;
        event.mFromButtonId = event.mId;
        const auto under = this->mScene.hit(tree, context.mLayout, event.mCursor, mode);
        const auto hit = under.mTarget;
        this->mCursorMode = mode;
        this->mWidgets.lockedHover(tree, mode == InputMode::Touch ? NoControl : under.mLocked);
        if (mode != InputMode::Touch || !cancel) bits |= this->hover(context, hit, event);
        if (stopped(bits, context.mLogic)) return bits;
        if (pressed) {
            bits |= this->button(context, hit, contact, event, true, cancel);
            if (mode == InputMode::Touch && event.mState == ButtonState::Up && !stopped(bits, context.mLogic))
                bits |= this->hover(context, NoControl, event);
            return bits;
        }
        auto dispatchTarget = hit;
        if (drag) {
            const auto threshold = std::max(0.f, this->mSwitches.mTouchDragThreshold);
            for (auto& [key, press] : this->mDown) {
                if (key.mMapped || key.mMode != mode || (mode == InputMode::Touch && key != contact)) continue;
                const auto target = press.mTarget.get(tree);
                if (!this->mScene.admits(tree, target)) continue;
                dispatchTarget = target;
                event.mState = ButtonState::Down;
                event.mPreviousState = ButtonState::Down;
                const auto delta = event.mCursor - press.mOrigin;
                if (mode == InputMode::Touch && delta.x * delta.x + delta.y * delta.y >= threshold * threshold)
                    press.mDragged = true;
                auto move = event;
                move.mPreviousState = ButtonState::Down;
                move.mState = ButtonState::Down;
                move.mFromButtonId = key.mId;
                if (mode == InputMode::Touch) move.mBag.mValues[fnv1a32Hash("#touch_id")] = static_cast<std::int64_t>(key.mId);
                bits |= this->interact(context, target, WidgetAction::Drag, move, key);
                if (stopped(bits, context.mLogic)) return bits;
            }
        }
        if (dispatchTarget == NoControl) return bits;
        event.mBag = inputBag(tree, dispatchTarget);
        if (const auto* wheel = std::get_if<PointerWheel>(&input)) {
            if (!finiteCursor(wheel->mDelta)) return bits;
            event.mValue = static_cast<double>(wheel->mDelta.y);
            event.mBag.mValues[fnv1a32Hash("#wheel_x")] = static_cast<double>(wheel->mDelta.x);
            bits |= this->interact(context, hit, WidgetAction::Wheel, event);
        }
        if (mode == InputMode::Touch) event.mBag.mValues[fnv1a32Hash("#touch_id")] = static_cast<std::int64_t>(contact.mId);
        this->mLastTarget = Target::from(tree, dispatchTarget);
        this->mLastPointer = event;
        this->mLastContact = contact;
        if (!stopped(bits, context.mLogic)) bits |= context.mLogic.sendEvent(event);
        if (!std::holds_alternative<PointerWheel>(input) && inputFlag(tree, dispatchTarget, "consume_hover_events"))
            bits |= ConsumeDispatch;
        return bits;
    }
} // namespace perlin::ui::engine::json
