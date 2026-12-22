#include "client/systems/input/InputManager.hpp"
#include "client/systems/config/UiExperiments.hpp"
#include "util/Utf8.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace perlin {
    bool InputManager::Matches(Action action, const Binding& binding) const {
        if (binding.device == Binding::Device::Gamepad)
            return options.GetPadKey(action) == binding;
        return options.GetKey(action) == binding;
    }

    void InputManager::Dispatch(const Binding& binding, bool ctrl) {
        if (rebinding) {
            if (binding.device == Binding::Device::Keyboard && binding.code == Key::Escape) {
                rebinding.reset();
                return;
            }
            options.SetKey(*rebinding, binding);
            rebinding.reset();
            options.Save();
            return;
        }
        for (size_t i = 0; i < kActionCount; i++)
            if (Matches(static_cast<Action>(i), binding)) {
                pressed.set(i);
                if (ctrl)
                    ctrlPressed.set(i);
            }
    }

    void InputManager::RecordGrabEscape() {
        // Three Esc presses within this real-time window release a plugin's input grab.
        constexpr auto escapeWindow = std::chrono::milliseconds(1500);
        const auto now = std::chrono::steady_clock::now();
        escapes = {escapes[1], escapes[2], now};
        if (escapes[0].time_since_epoch().count() != 0 && now - escapes[0] < escapeWindow)
            failsafe = true;
    }

    void InputManager::PollLookAndScroll() {
        const float mouseX = input.MouseX();
        const float mouseY = input.MouseY();
        look = {};
        const auto wheel = input.TakeWheelSources();
        scroll = wheel.Total();
        nonMouseScroll = wheel.other;
        if (grabMouse && scroll != 0.0f) {
            PluginInput wheelEvent;
            wheelEvent.type = PluginInput::Type::Wheel;
            wheelEvent.y = scroll;
            pluginEvents.push_back(wheelEvent);
            scroll = 0.0f;
        }
        if (grabMouse)
            nonMouseScroll = 0.0f;
        float deltaX = 0, deltaY = 0;
        input.TakeMouseDelta(deltaX, deltaY);
        if (blocked) {
            look = {};
            pressed.reset();
        } else if (grabMouse) {
            look = {};
        } else if (input.Captured()) {
            const float sensitivity = options.mouseSensitivity;
            look.yaw = deltaX * sensitivity;
            look.pitch = deltaY * sensitivity * (options.invertMouse ? 1.0f : -1.0f);
            constexpr float maxPollSeconds = 0.1f;
            constexpr float degreesPerSecond = 170.0f;
            const auto now = std::chrono::steady_clock::now();
            const float elapsedSeconds =
                lastPoll.time_since_epoch().count() == 0
                    ? 0.0f
                    : std::min(maxPollSeconds, std::chrono::duration<float>(now - lastPoll).count());
            lastPoll = now;
            const float stickX = input.PadLookX(), stickY = input.PadLookY();
            if (elapsedSeconds > 0.0f && (stickX != 0.0f || stickY != 0.0f)) {
                const float speed = degreesPerSecond * options.padSensitivity;
                const auto curve = [](float v) {
                    return v * std::fabs(v);
                };
                look.yaw += curve(stickX) * speed * elapsedSeconds;
                look.pitch += curve(stickY) * speed * elapsedSeconds * (options.padInvertY ? 1.0f : -1.0f);
            }
        } else if (haveMouse && IsDown(Action::Look)) {
            const float sensitivity = options.mouseSensitivity;
            look.yaw = (mouseX - lastMouseX) * sensitivity;
            look.pitch = (mouseY - lastMouseY) * sensitivity * (options.invertMouse ? 1.0f : -1.0f);
        }
        lastMouseX = mouseX;
        lastMouseY = mouseY;
        haveMouse = true;
    }

    void InputManager::Poll(const MouseButtonFilter& mouseFilter, const PrimaryFilter& primaryFilter) {
        bool menuPress = false;
        pressed.reset();
        ctrlPressed.reset();
        InputEvent event;
        typed.clear();
        guiButtons.clear();
        pluginEvents.clear();
        while (input.events.try_dequeue(event)) {
            if (event.type == InputEvent::MouseDown || event.type == InputEvent::MouseUp) {
                if (event.key < 0 || event.key >= Input::kMouseButtonCount)
                    continue;
                const bool down = event.type == InputEvent::MouseDown;
                if (!down)
                    polledButtons.reset(event.key);
                // A top-layer control owns the whole click, including held-state polling.
                if (event.key == Mouse::Left) {
                    if (!down && input.consumedPrimary.exchange(false))
                        continue;
                    if (down && primaryFilter && primaryFilter(event.x, event.y)) {
                        input.consumedPrimary = true;
                        polledButtons.reset(Mouse::Left);
                        continue;
                    }
                }
                // Observation/cancellation before gameplay dispatch. A rejected press cannot
                // become a held repeat, even across frames. Releases always clear state.
                const bool cancel = mouseFilter && event.physicalMouse && !grabMouse && !input.TextMode() &&
                                    !blocked && !rebinding && input.Captured() &&
                                    mouseFilter(event.key, down, event.x, event.y);
                if (down && cancel) {
                    polledButtons.reset(event.key);
                    continue;
                }
                if (down)
                    polledButtons.set(event.key);
            }
            if (grabMouse || grabKeyboard) {
                PluginInput pluginEvent;
                pluginEvent.ctrl = input.IsKeyDown(Key::Control);
                pluginEvent.shift = input.IsKeyDown(Key::Shift);
                pluginEvent.alt = input.IsKeyDown(Key::Alt);
                if (event.type == InputEvent::MouseMove && grabMouse) {
                    pluginEvent.type = PluginInput::Type::Move;
                    pluginEvent.x = event.x;
                    pluginEvent.y = event.y;
                    if (!pluginEvents.empty() && pluginEvents.back().type == PluginInput::Type::Move)
                        pluginEvents.back() = pluginEvent;
                    else
                        pluginEvents.push_back(pluginEvent);
                    continue;
                }
                if ((event.type == InputEvent::MouseDown || event.type == InputEvent::MouseUp) && grabMouse) {
                    pluginEvent.type = PluginInput::Type::Button;
                    pluginEvent.code = event.key;
                    pluginEvent.down = event.type == InputEvent::MouseDown;
                    pluginEvent.x = event.x;
                    pluginEvent.y = event.y;
                    pluginEvents.push_back(pluginEvent);
                    continue;
                }
                if (grabKeyboard && (event.type == InputEvent::KeyDown || event.type == InputEvent::KeyUp ||
                                     event.type == InputEvent::KeyRepeat)) {
                    pluginEvent.type = PluginInput::Type::Key;
                    pluginEvent.code = event.key;
                    pluginEvent.down = event.type != InputEvent::KeyUp;
                    pluginEvent.repeat = event.type == InputEvent::KeyRepeat;
                    pluginEvents.push_back(pluginEvent);
                    if (event.type == InputEvent::KeyDown && event.key == Key::Escape)
                        RecordGrabEscape();
                    continue;
                }
                if (grabKeyboard && event.type == InputEvent::Char) {
                    pluginEvent.type = PluginInput::Type::Text;
                    pluginEvent.code = event.key;
                    const int codepoint = event.key;
                    if (codepoint > 0 && codepoint <= 0x10FFFF &&
                        !(codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
                        AppendUtf8(pluginEvent.text, static_cast<char32_t>(codepoint));
                        pluginEvents.push_back(pluginEvent);
                    }
                    continue;
                }
            }
            if (event.type == InputEvent::MouseDown && event.key == Mouse::Left &&
                (input.TextMode() || input.FreeCursor() || !input.Captured()))
                menuPress = true;
            if (input.TextMode()) {
                if ((event.type == InputEvent::MouseDown || event.type == InputEvent::MouseUp) &&
                    (event.key == Mouse::Left || event.key == Mouse::Right))
                    guiButtons.push_back(event);
                else if (event.type == InputEvent::MouseMove &&
                         (polledButtons.test(Mouse::Left) || polledButtons.test(Mouse::Right))) {
                    // Preserve the path across distinct slots, but suppress
                    // duplicate pointer positions emitted by some backends.
                    if (guiButtons.empty() || guiButtons.back().type != InputEvent::MouseMove ||
                        guiButtons.back().x != event.x || guiButtons.back().y != event.y)
                        guiButtons.push_back(event);
                }
                if (event.type == InputEvent::Char)
                    typed.push_back({true, event.key, false});
                else if (event.type == InputEvent::KeyDown || event.type == InputEvent::KeyRepeat)
                    typed.push_back({false, event.key, event.ctrl || event.command, event.shift, -1,
                                     event.type == InputEvent::KeyRepeat});
                if (event.type == InputEvent::MouseDown && event.key >= Mouse::Middle) {
                    if (event.key != Mouse::Middle)
                        typed.push_back({false, 0, event.ctrl, event.shift, event.key});
                    if (options.GetKey(Action::MenuBack) == Binding::MouseButton(event.key))
                        typed.push_back({false, Key::Escape, false, false, event.key});
                } else if (event.type == InputEvent::KeyDown && event.key != Key::Escape &&
                           options.GetKey(Action::MenuBack) == Binding::KeyboardKey(event.key)) {
                    typed.push_back({false, Key::Escape, false, false});
                }
                // Fullscreen toggles from menus too; text never types this key.
                if (event.type == InputEvent::KeyDown && !rebinding &&
                    options.GetKey(Action::Fullscreen) == Binding::KeyboardKey(event.key))
                    pressed.set(static_cast<size_t>(Action::Fullscreen));
                continue;
            }
            if (event.type == InputEvent::KeyDown) {
                if (event.key != Key::F3 && input.IsKeyDown(Key::F3))
                    continue;
                Dispatch(Binding::KeyboardKey(event.key), event.ctrl);
            } else if (event.type == InputEvent::MouseDown)
                Dispatch(Binding::MouseButton(event.key), event.ctrl);
            else if (event.type == InputEvent::PadDown)
                Dispatch(Binding::PadButton(event.key));
        }

        if (ui::UiExperiments())
            input.menuTap.store(menuPress, std::memory_order_relaxed);
        for (int button = 0; button < Input::kMouseButtonCount; button++)
            if (!input.IsMouseDown(button))
                polledButtons.reset(button);

        PollLookAndScroll();
        if (!blocked && !input.TextMode())
            pressed |= controlPressed;
        controlPressed.reset();
    }

    bool InputManager::InjectedDown(Action action) const {
        if (!ActionAllowed(action, true) || (modFreeze && Freezable(action)))
            return false;
        if (controlled)
            return controlTick < controlUntil && controlActions.test(static_cast<size_t>(action));
        return holds[static_cast<size_t>(action)] > std::chrono::steady_clock::now();
    }

    bool InputManager::IsDown(Action action) const {
        if (modFreeze && Freezable(action))
            return false;
        return IsDownUnfrozen(action);
    }

    bool InputManager::IsDownUnfrozen(Action action) const {
        return IsDownImpl(action, true);
    }

    bool InputManager::ActionAllowed(Action action, bool applyServerLocks) const {
        if (blocked && action != Action::DebugScreen)
            return false;
        if (input.TextMode())
            return false;
        if (applyServerLocks && locks) {
            const bool all = (locks & 4u) != 0;
            switch (action) {
            case Action::Forward:
                if (all || (locks & 512u))
                    return false;
                break;
            case Action::Back:
                if (all || (locks & 1024u))
                    return false;
                break;
            case Action::Left:
                if (all || (locks & 2048u) || (locks & 16u))
                    return false;
                break;
            case Action::Right:
                if (all || (locks & 4096u) || (locks & 16u))
                    return false;
                break;
            case Action::Jump:
                if (all || (locks & 64u))
                    return false;
                break;
            case Action::Sneak:
                if (locks & 32u)
                    return false;
                break;
            default:
                break;
            }
        }
        return true;
    }

    namespace {
        bool MovementAction(Action action) {
            return action == Action::Forward || action == Action::Back || action == Action::Left ||
                   action == Action::Right;
        }

        bool AnalogBinding(const Binding& binding) {
            return binding.device == Binding::Device::Gamepad && binding.code >= Pad::LeftStickUp &&
                   binding.code <= Pad::RightStickRight;
        }
    }

    float InputManager::PadMovementValue(Action action) const {
        const Binding& binding = options.GetPadKey(action);
        if (!AnalogBinding(binding))
            return 0;
        switch (binding.code) {
        case Pad::LeftStickUp:
            return std::max(0.0f, -input.PadMoveY());
        case Pad::LeftStickDown:
            return std::max(0.0f, input.PadMoveY());
        case Pad::LeftStickLeft:
            return std::max(0.0f, -input.PadMoveX());
        case Pad::LeftStickRight:
            return std::max(0.0f, input.PadMoveX());
        case Pad::RightStickUp:
            return std::max(0.0f, -input.PadLookY());
        case Pad::RightStickDown:
            return std::max(0.0f, input.PadLookY());
        case Pad::RightStickLeft:
            return std::max(0.0f, -input.PadLookX());
        case Pad::RightStickRight:
            return std::max(0.0f, input.PadLookX());
        default:
            return 0;
        }
    }

    bool InputManager::IsDownImpl(Action action, bool applyServerLocks, bool includeAnalog) const {
        if (!ActionAllowed(action, applyServerLocks))
            return false;
        if (controlled)
            return controlTick < controlUntil && controlActions.test(static_cast<size_t>(action));
        if (holds[static_cast<size_t>(action)] > std::chrono::steady_clock::now())
            return true;
        const Binding& pb = options.GetPadKey(action);
        if (MovementAction(action) && AnalogBinding(pb)) {
            if (includeAnalog && Device() == InputDevice::Gamepad && PadMovementValue(action) > 0)
                return true;
        } else if (pb.device == Binding::Device::Gamepad && input.IsPadDown(pb.code)) {
            return true;
        }
        const Binding& b = options.GetKey(action);
        if ((grabMouse && b.device == Binding::Device::Mouse) ||
            (grabKeyboard && b.device == Binding::Device::Keyboard))
            return false;
        switch (b.device) {
        case Binding::Device::Keyboard:
            return input.IsKeyDown(b.code);
        case Binding::Device::Mouse:
            return input.IsMouseDown(b.code) && polledButtons.test(b.code & Input::kMouseButtonMask);
        default:
            return false;
        }
    }

    float InputManager::Axis(Action positive, Action negative) const {
        if (positive == Action::Forward && negative == Action::Back)
            return Movement(true).forward;
        if (positive == Action::Right && negative == Action::Left)
            return Movement(true).strafe;
        return (IsDown(positive) ? 1.0f : 0.0f) - (IsDown(negative) ? 1.0f : 0.0f);
    }

    float InputManager::AxisBeforeServerLocks(Action positive, Action negative) const {
        if (positive == Action::Forward && negative == Action::Back)
            return Movement(false).forward;
        if (positive == Action::Right && negative == Action::Left)
            return Movement(false).strafe;
        const auto down = [this](Action action) {
            return !(modFreeze && Freezable(action)) && IsDownImpl(action, false);
        };
        return (down(positive) ? 1.0f : 0.0f) - (down(negative) ? 1.0f : 0.0f);
    }

    MoveAxes InputManager::AnalogMovement(bool applyServerLocks) const {
        if (modFreeze || controlled)
            return {};
        MoveAxes result;
        if (Device() == InputDevice::Gamepad) {
            const auto value = [&](Action action) {
                return ActionAllowed(action, applyServerLocks) ? PadMovementValue(action) : 0.0f;
            };
            result = {value(Action::Right) - value(Action::Left),
                      value(Action::Forward) - value(Action::Back)};
        } else if (Device() == InputDevice::Touch) {
            result = {input.TouchMoveX(), -input.TouchMoveY()};
            const auto allowed = [&](Action action) {
                const Binding& binding = options.GetKey(action);
                return ActionAllowed(action, applyServerLocks) &&
                       !(grabKeyboard && binding.device == Binding::Device::Keyboard) &&
                       !(grabMouse && binding.device == Binding::Device::Mouse);
            };
            if (!allowed(result.strafe < 0 ? Action::Left : Action::Right))
                result.strafe = 0;
            if (!allowed(result.forward < 0 ? Action::Back : Action::Forward))
                result.forward = 0;
        }
        const float length = std::hypot(result.strafe, result.forward);
        if (!std::isfinite(length))
            return {};
        if (length > 1) {
            result.strafe /= length;
            result.forward /= length;
        }
        return result;
    }

    MoveAxes InputManager::Movement(bool applyServerLocks) const {
        const MoveAxes analog = AnalogMovement(applyServerLocks);
        if (analog.strafe != 0 || analog.forward != 0)
            return analog;
        const auto value = [&](Action action) {
            return !modFreeze && IsDownImpl(action, applyServerLocks, false) ? 1.0f : 0.0f;
        };
        return {value(Action::Right) - value(Action::Left), value(Action::Forward) - value(Action::Back)};
    }
}
