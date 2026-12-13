#include "client/ui/engine/json/input/InputHistory.hpp"
#include "client/ui/engine/UiTypes.hpp"
#include <cstddef>
#include <variant>
namespace perlin::ui::engine::json {
    ObservedButton InputHistory::observe(const UiInputEvent& input) {
        InputContact contact;
        ButtonState current{};
        bool motion{};
        if (const auto* key = std::get_if<MappedButton>(&input)) {
            contact = { key->mMode, key->mId, true };
            current = key->mState;
        } else if (const auto* mouse = std::get_if<PointerButton>(&input)) {
            contact = { InputMode::Mouse, mouse->mButton };
            current = mouse->mState;
        } else if (const auto* touch = std::get_if<TouchPoint>(&input)) {
            contact = { InputMode::Touch, touch->mId };
            motion = touch->mPhase == TouchPhase::Move;
            current = touch->mPhase == TouchPhase::Begin ? ButtonState::Down : ButtonState::Up;
        } else
            return {};
        ObservedButton result{ this->mDown.contains(contact) ? ButtonState::Down : ButtonState::Up };
        constexpr std::size_t MaxHeld{ 256 };
        if (motion) return result;
        if (current == ButtonState::Up) {
            this->mDown.erase(contact);
            result.mReleased = contact;
        } else if (this->mDown.size() < MaxHeld)
            this->mDown.insert(contact);
        return result;
    }
} // namespace perlin::ui::engine::json
