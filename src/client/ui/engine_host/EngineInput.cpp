#include "client/ui/engine_host/EngineInput.hpp"

#include "client/ui/engine/util/FnvHash.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace perlin::ui::engine_host {
    namespace {
        struct Mapping {
            int key;
            std::string_view name;
        };
        // Menu and edit actions the engine routes by hashed identifier. Perlin
        // resolves its own bindings for gameplay; only these reach authored UI.
        constexpr Mapping kKeyMappings[] = {
            { Key::Escape, "button.menu_cancel" },
            { Key::Enter, "button.menu_select" },
            { Key::Space, "button.menu_select" },
            { Key::Tab, "button.menu_tab_select" },
            { Key::Up, "button.menu_up" },
            { Key::Down, "button.menu_down" },
            { Key::Left, "button.menu_left" },
            { Key::Right, "button.menu_right" },
            { Key::PageUp, "button.menu_page_up" },
            { Key::PageDown, "button.menu_page_down" },
            { Key::Home, "button.menu_home" },
            { Key::End, "button.menu_end" },
            { Key::Backspace, "button.edit_backspace" },
            { Key::Delete, "button.edit_delete" },
        };
        std::uint32_t actionId(std::string_view name) {
            return engine::fnv1a32Hash(name);
        }
        // Only the actions an authored screen can act on get an engine mapping
        // identifier; gameplay actions never reach JSON UI.
        std::string_view mappingFor(Action action) {
            switch (action) {
            case Action::MenuBack:
                return "button.menu_cancel";
            case Action::Pause:
                return "button.menu_pause";
            case Action::Inventory:
                return "button.menu_inventory";
            case Action::PlayerList:
                return "button.menu_player_list";
            case Action::Chat:
                return "button.menu_chat";
            case Action::Jump:
                return "button.menu_select";
            case Action::Sneak:
                return "button.menu_secondary_select";
            default:
                return {};
            }
        }
        engine::InputMode modeFor(InputDevice device) {
            switch (device) {
            case InputDevice::Touch:
                return engine::InputMode::Touch;
            case InputDevice::Gamepad:
                return engine::InputMode::Gamepad;
            default:
                return engine::InputMode::Mouse;
            }
        }
        void appendUtf8(char32_t code, std::string& out) {
            if (code <= 0x7F) {
                out.push_back(static_cast<char>(code));
            } else if (code <= 0x7FF) {
                out.push_back(static_cast<char>(0xC0 | (code >> 6)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            } else if (code <= 0xFFFF) {
                out.push_back(static_cast<char>(0xE0 | (code >> 12)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            } else if (code <= 0x10FFFF) {
                out.push_back(static_cast<char>(0xF0 | (code >> 18)));
                out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
                out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
            }
        }
    } // namespace

    void EngineInput::reset() {
        mPointer = {};
        mHeld.reset();
        mMode = engine::InputMode::Mouse;
    }
    void EngineInput::mapped(
        std::uint32_t action, bool down, engine::InputMode mode, std::vector<engine::UiInputEvent>& out
    ) {
        out.emplace_back(engine::MappedButton{
            action, down ? engine::ButtonState::Down : engine::ButtonState::Up, mode
        });
    }
    void EngineInput::keyEvent(int key, bool down, std::vector<engine::UiInputEvent>& out) {
        for (const auto& mapping : kKeyMappings)
            if (mapping.key == key) {
                this->mapped(actionId(mapping.name), down, engine::InputMode::Keyboard, out);
                return;
            }
    }
    void EngineInput::character(char32_t code, std::vector<engine::UiInputEvent>& out) {
        if (code == 0 || code > 0x10FFFF) return;
        std::string text;
        appendUtf8(code, text);
        out.emplace_back(engine::TextInput{ std::move(text) });
    }
    void EngineInput::collect(
        InputManager& manager, const Input& input, float guiScale, glm::vec2 pointerOrigin,
        std::vector<engine::UiInputEvent>& out
    ) {
        const auto scale = guiScale > 0.001F ? guiScale : 1.F;
        // Framebuffer pixels to viewport-local GUI units: a split-screen viewport
        // passes its own top-left corner so pointer positions stay local to it.
        const auto unit = [&](float x, float y) {
            return (glm::vec2{ x, y } - pointerOrigin) / scale;
        };
        mMode = modeFor(manager.Device());
        const auto position = unit(input.MouseX(), input.MouseY());
        if (position != mPointer) {
            mPointer = position;
            out.emplace_back(engine::PointerMove{ mPointer });
        }
        // Pointer transitions arrive in order, including both edges of a click
        // inside one frame.
        for (const auto& event : manager.TakeGuiButtons()) {
            const auto at = unit(event.x, event.y);
            mPointer = at;
            switch (event.type) {
            case InputEvent::MouseMove:
                out.emplace_back(engine::PointerMove{ at });
                break;
            case InputEvent::MouseDown:
                out.emplace_back(engine::PointerButton{
                    at, static_cast<std::uint32_t>(std::max(0, event.key)), engine::ButtonState::Down
                });
                break;
            case InputEvent::MouseUp:
                out.emplace_back(engine::PointerButton{
                    at, static_cast<std::uint32_t>(std::max(0, event.key)), engine::ButtonState::Up
                });
                break;
            default:
                break;
            }
        }
        const auto wheel = manager.Scroll();
        if (wheel != 0.F)
            out.emplace_back(engine::PointerWheel{ mPointer, glm::vec2{ 0.F, wheel } });
        for (const auto& typed : manager.TakeTyped()) {
            if (typed.character) {
                this->character(static_cast<char32_t>(typed.key), out);
                continue;
            }
            this->keyEvent(typed.key, true, out);
            this->keyEvent(typed.key, false, out);
        }
        // Pad edges are polled, so they are diffed against the previous frame and
        // emitted down-then-up to keep the engine's press bookkeeping exact.
        for (std::size_t index{}; index < static_cast<std::size_t>(Action::Count); ++index) {
            const auto action = static_cast<Action>(index);
            const bool down = manager.IsDown(action);
            if (down == mHeld.test(index)) continue;
            mHeld.set(index, down);
            const auto name = mappingFor(action);
            if (!name.empty()) this->mapped(actionId(name), down, engine::InputMode::Gamepad, out);
        }
    }
} // namespace perlin::ui::engine_host
