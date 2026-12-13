#pragma once
// Translates Perlin's queued input into the JSON UI engine's event stream.
//
// Perlin queues GUI transitions in arrival order (`TakeGuiButtons`), keeps text
// entry in a second queue (`TakeTyped`) and exposes the pointer in framebuffer
// pixels. The engine wants viewport-local GUI units, ordered pointer events and
// mapping-button edges with FNV-1a identifiers, so this adapter owns the
// conversion and remembers the previous mapped-button state between frames.

#include "client/systems/input/Input.hpp"
#include "client/systems/input/InputManager.hpp"
#include "client/ui/engine/UiTypes.hpp"

#include <glm/vec2.hpp>

#include <array>
#include <bitset>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace perlin::ui::engine_host {
    class EngineInput {
    public:
        // guiScale converts framebuffer pixels to GUI units. pointerOrigin is
        // subtracted first, so a split-screen viewport can pass its own corner.
        void collect(
            InputManager& manager, const Input& input, float guiScale, glm::vec2 pointerOrigin,
            std::vector<engine::UiInputEvent>& out
        );

        // The engine reports hover and press state to controllers; this exposes
        // the pointer it last saw for tooltips and cursor drawing.
        [[nodiscard]] glm::vec2 pointer() const {
            return mPointer;
        }
        [[nodiscard]] engine::InputMode mode() const {
            return mMode;
        }
        void reset();

    private:
        void mapped(std::uint32_t action, bool down, engine::InputMode mode, std::vector<engine::UiInputEvent>& out);
        void keyEvent(int key, bool down, std::vector<engine::UiInputEvent>& out);
        void character(char32_t code, std::vector<engine::UiInputEvent>& out);

        glm::vec2 mPointer{};
        engine::InputMode mMode{ engine::InputMode::Mouse };
        std::bitset<static_cast<std::size_t>(Action::Count)> mHeld{};
        std::uint32_t mWheelSerial{};
    };
} // namespace perlin::ui::engine_host
