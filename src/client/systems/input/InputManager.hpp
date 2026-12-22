#pragma once
#include "client/systems/input/LookDelta.hpp"
#include "client/systems/config/Options.hpp"
#include "client/systems/input/Input.hpp"
#include "client/systems/bindings/KeyMapping.hpp"

#include <array>
#include <bitset>
#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>
#include <utility>

namespace perlin {
    struct MoveAxes {
        float strafe = 0;
        float forward = 0;
    };

    class InputManager {
    public:
        InputManager(Input& input, Options& options) : input(input), options(options) {}

        using MouseButtonFilter = std::function<bool(int, bool, float, float)>;
        using PrimaryFilter = std::function<bool(float, float)>;
        void Poll(const MouseButtonFilter& mouseFilter = {}, const PrimaryFilter& primaryFilter = {});
        bool InjectedDown(Action action) const;

        bool IsDown(Action action) const;
        bool IsDownUnfrozen(Action action) const;
        void SetModFreeze(bool on) {
            modFreeze = on;
        }
        void SetControlActions(std::bitset<kActionCount> actions, uint64_t untilTick) {
            controlPressed |=
                actions & ~(controlTick < controlUntil ? controlActions : std::bitset<kActionCount>{});
            controlActions = actions;
            controlUntil = untilTick;
            controlled = true;
        }
        void SetControlTick(uint64_t tick) {
            controlTick = tick;
        }
        static bool Freezable(Action action) {
            switch (action) {
            case Action::Forward:
            case Action::Back:
            case Action::Left:
            case Action::Right:
            case Action::Jump:
            case Action::Sneak:
            case Action::Sprint:
            case Action::Attack:
            case Action::Use:
                return true;
            default:
                return false;
            }
        }
        bool Pressed(Action action) const {
            return pressed.test(static_cast<size_t>(action)) && !(modFreeze && Freezable(action));
        }
        bool PressedWithControl(Action action) const {
            return Pressed(action) && ctrlPressed.test(static_cast<size_t>(action));
        }
        float Axis(Action positive, Action negative) const;
        float AxisBeforeServerLocks(Action positive, Action negative) const;
        MoveAxes AnalogMovement() const {
            return AnalogMovement(true);
        }
        InputDevice Device() const {
            return input.ActiveDevice();
        }
        InputInteraction Interaction() const {
            return Device() == InputDevice::Touch && input.TouchInteract() ? InputInteraction::Touch
                                                                           : InputInteraction::Crosshair;
        }
        LookDelta Look() const {
            return (locks & LockLook) ? LookDelta{} : look;
        }
        float Scroll() const {
            return scroll;
        }
        float HotbarScroll() const {
            return options.mouseWheelHotbar ? scroll : nonMouseScroll;
        }

        struct Typed {
            bool character = false;
            int key = 0;
            bool ctrl = false;
            bool shift = false;
            int mouse = -1;
            bool repeat = false;
        };
        std::vector<Typed> TakeTyped() {
            return std::move(typed);
        }
        // Keep transitions in order, even when both edges occur in one frame.
        std::vector<InputEvent> TakeGuiButtons() {
            return std::exchange(guiButtons, {});
        }

        struct PluginInput {
            enum class Type { Move, Button, Wheel, Key, Text } type = Type::Move;
            int code = 0;
            bool down = false, repeat = false, ctrl = false, shift = false, alt = false;
            float x = 0, y = 0;
            std::string text;
        };
        void SetPluginGrab(bool mouse, bool keyboard) {
            grabMouse = mouse;
            grabKeyboard = keyboard;
        }
        std::vector<PluginInput> TakePluginInput() {
            return std::move(pluginEvents);
        }
        bool TakeGrabFailsafe() {
            const bool v = failsafe;
            failsafe = false;
            return v;
        }

        // Mod holds expire in real time. External controls instead follow the local player tick.
        void Hold(Action action, std::chrono::steady_clock::time_point until) {
            holds[static_cast<size_t>(action)] = until;
        }
        const Input& Raw() const {
            return input;
        }
        void Inject(Action action) {
            pressed.set(static_cast<size_t>(action));
        }
        void SetBlocked(bool b) {
            blocked = b;
        }
        void SetServerLocks(uint32_t value) {
            locks = value;
        }
        bool Blocked() const {
            return blocked;
        }
        void BeginRebind(Action action) {
            rebinding = action;
        }
        bool Rebinding() const {
            return rebinding.has_value();
        }

    private:
        void RecordGrabEscape();
        void PollLookAndScroll();
        void Dispatch(const Binding& pressedBinding, bool ctrl = false);
        bool Matches(Action action, const Binding& binding) const;
        bool ActionAllowed(Action action, bool applyServerLocks) const;
        bool IsDownImpl(Action action, bool applyServerLocks, bool includeAnalog = true) const;
        MoveAxes AnalogMovement(bool applyServerLocks) const;
        MoveAxes Movement(bool applyServerLocks) const;
        float PadMovementValue(Action action) const;

        Input& input;
        Options& options;
        std::bitset<kActionCount> pressed, ctrlPressed;
        // Mouse buttons whose press this manager has polled. The platform thread raises a button
        // before its press event is queued, so a click landing after Poll would otherwise read as
        // held for the rest of the frame and become a press on the next one.
        std::bitset<Input::kMouseButtonCount> polledButtons;
        bool controlled = false;
        std::bitset<kActionCount> controlActions, controlPressed;
        uint64_t controlTick = 0, controlUntil = 0;
        std::optional<Action> rebinding;
        std::vector<Typed> typed;
        std::vector<InputEvent> guiButtons;
        LookDelta look;
        float scroll = 0, nonMouseScroll = 0;
        float lastMouseX = 0, lastMouseY = 0;
        bool haveMouse = false;
        std::chrono::steady_clock::time_point lastPoll;
        bool blocked = false;
        bool grabMouse = false, grabKeyboard = false, failsafe = false;
        std::vector<PluginInput> pluginEvents;
        std::array<std::chrono::steady_clock::time_point, 3> escapes{};
        // These masks describe the actions Perlin filters for each incoming bit.
        enum InputLock : uint32_t {
            LockLook = 2u,
            LockMovement = 4u,
            LockStrafe = 16u,
            LockSneak = 32u,
            LockJump = 64u,
            LockForward = 512u,
            LockBack = 1024u,
            LockLeft = 2048u,
            LockRight = 4096u,
        };
        uint32_t locks = 0;
        bool modFreeze = false;
        std::array<std::chrono::steady_clock::time_point, kActionCount> holds{};
    };
}
