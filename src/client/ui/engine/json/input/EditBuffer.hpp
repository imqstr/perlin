#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace perlin::ui::engine::json {
    enum class EditAction {
        Left,
        Right,
        Up,
        Down,
        Home,
        End,
        SelectAll,
        Backspace,
        Delete,
        Enter,
        Submit,
        Cancel
    };
    struct EditCommand {
        EditAction mAction{};
        bool mExtend{};
    };
    [[nodiscard]] std::optional<EditCommand> editCommand(std::uint32_t id);
    struct EditRules {
        std::string mType{};
        std::size_t mLength{ 65536 };
        bool mNewline{};
    };
    class EditBuffer {
    public:
        static constexpr std::size_t MaxBytes{ 65536 };
        [[nodiscard]] const std::string& text() const {
            return this->mText;
        }
        [[nodiscard]] std::string display() const;
        [[nodiscard]] std::size_t caret() const;
        [[nodiscard]] std::size_t anchor() const;
        bool insert(std::string_view input, const EditRules& rules, const UiBehaviourSwitches& switches);
        void compose(
            std::string_view input, std::uint32_t start, std::uint32_t length, const EditRules& rules,
            const UiBehaviourSwitches& switches
        );
        void cancel();
        bool command(EditCommand command, const EditRules& rules, const UiBehaviourSwitches& switches);

    private:
        std::string mText{};
        std::size_t mAnchor{};
        std::size_t mCaret{};
        std::optional<std::size_t> mColumn{};
        struct Preedit {
            std::string mText{};
            std::size_t mAnchor{};
            std::size_t mCaret{};
        };
        std::optional<Preedit> mPending{};
        [[nodiscard]] std::optional<Preedit> prepare(
            std::string_view input, std::size_t start, std::size_t end, const EditRules& rules,
            const UiBehaviourSwitches& switches
        ) const;
    };
} // namespace perlin::ui::engine::json
