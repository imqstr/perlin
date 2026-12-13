#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <compare>
#include <cstdint>
#include <optional>
#include <set>
namespace perlin::ui::engine::json {
    struct InputContact {
        InputMode mMode{};
        std::uint32_t mId{};
        bool mMapped{};
        auto operator<=>(const InputContact&) const = default;
    };
    struct ObservedButton {
        ButtonState mPrevious{};
        std::optional<InputContact> mReleased{};
    };
    class InputHistory {
    public:
        [[nodiscard]] bool held(InputContact contact) const {
            return this->mDown.contains(contact);
        }
        ObservedButton observe(const UiInputEvent& input);

    private:
        std::set<InputContact> mDown{};
    };
} // namespace perlin::ui::engine::json
