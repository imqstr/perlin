#include "client/ui/engine/json/input/EditBuffer.hpp"
#include "client/ui/engine/util/FnvHash.hpp"
#include "client/ui/engine/util/Utf8Cursor.hpp"
#include "client/ui/engine/util/Utf8Decode.hpp"
#include <algorithm>
#include <array>
#include <utility>

namespace perlin::ui::engine::json {
    namespace {
        std::size_t lineStart(std::string_view text, std::size_t offset) {
            if (!offset) return 0;
            auto previous = text.rfind('\n', offset - 1);
            return previous == text.npos ? 0 : previous + 1;
        }
        std::size_t lineEnd(std::string_view text, std::size_t offset) {
            auto next = text.find('\n', offset);
            return next == text.npos ? text.size() : next;
        }
        bool allowed(char32_t cp, const EditRules& rules, const UiBehaviourSwitches& switches) {
            if (cp == '\n') return rules.mNewline;
            if (cp < 0x20 || (cp >= 0x7f && cp <= 0x9f)) return false;
            const bool digit = cp >= U'0' && cp <= U'9';
            if (rules.mType == "NumberChars")
                return digit || (switches.mEditNumberPunctuation && (cp == '.' || cp == '-' || cp == '+'));
            if (rules.mType == "IdentifierChars")
                return digit || (cp >= U'A' && cp <= U'Z') || (cp >= U'a' && cp <= U'z') || cp == U'_'
                       || (switches.mEditIdentifierPunctuation && (cp == '.' || cp == '-'));
            return !switches.mEditExtendedLatin1Only || cp <= 0xff;
        }
    } // namespace
    std::optional<EditCommand> editCommand(std::uint32_t id) {
        constexpr std::array Names{
            std::pair{ "button.edit_left",       EditAction::Left      },
            std::pair{ "button.edit_right",      EditAction::Right     },
            std::pair{ "button.edit_up",         EditAction::Up        },
            std::pair{ "button.edit_down",       EditAction::Down      },
            std::pair{ "button.edit_home",       EditAction::Home      },
            std::pair{ "button.edit_end",        EditAction::End       },
            std::pair{ "button.edit_select_all", EditAction::SelectAll },
            std::pair{ "button.edit_backspace",  EditAction::Backspace },
            std::pair{ "button.edit_delete",     EditAction::Delete    },
            std::pair{ "button.edit_enter",      EditAction::Enter     },
            std::pair{ "button.edit_submit",     EditAction::Submit    },
            std::pair{ "button.edit_cancel",     EditAction::Cancel    },
            std::pair{ "button.menu_left",       EditAction::Left      },
            std::pair{ "button.menu_right",      EditAction::Right     },
            std::pair{ "button.menu_up",         EditAction::Up        },
            std::pair{ "button.menu_down",       EditAction::Down      }
        };
        for (const auto& [name, action] : Names)
            if (id == fnv1a32Hash(name)) return EditCommand{ action, false };
        constexpr std::array Select{
            std::pair{ "button.edit_select_left",  EditAction::Left  },
            std::pair{ "button.edit_select_right", EditAction::Right },
            std::pair{ "button.edit_select_up",    EditAction::Up    },
            std::pair{ "button.edit_select_down",  EditAction::Down  },
            std::pair{ "button.edit_select_home",  EditAction::Home  },
            std::pair{ "button.edit_select_end",   EditAction::End   }
        };
        for (const auto& [name, action] : Select)
            if (id == fnv1a32Hash(name)) return EditCommand{ action, true };
        return {};
    }
    std::optional<EditBuffer::Preedit> EditBuffer::prepare(
        std::string_view input, std::size_t start, std::size_t end, const EditRules& rules, const UiBehaviourSwitches& switches
    ) const {
        if (input.size() > MaxBytes) return {};
        const auto lo = std::min(this->mAnchor, this->mCaret), hi = std::max(this->mAnchor, this->mCaret);
        const std::string_view original{ this->mText };
        const auto remaining = original.size() - (hi - lo);
        const auto used = switches.mEditLengthInBytes
                              ? remaining
                              : utf8Characters(original.substr(0, lo)) + utf8Characters(original.substr(hi));
        auto budget = rules.mLength - std::min(used, rules.mLength);
        const auto available = MaxBytes - remaining;
        Preedit result{};
        std::size_t position{};
        bool full{};
        while (!input.empty()) {
            const auto previous = input;
            auto cp = takeUtf8(input);
            if (!cp) return {};
            auto originalWidth = previous.size() - input.size();
            std::size_t units = switches.mEditImeOffsetsInBytes ? originalWidth : 1;
            auto piece = previous.substr(0, originalWidth);
            if (*cp == '\r') {
                if (input.starts_with('\n')) {
                    input.remove_prefix(1);
                    ++units;
                }
                cp = U'\n';
                piece = "\n";
            }
            if (allowed(*cp, rules, switches) && !full) {
                const auto cost = switches.mEditLengthInBytes ? piece.size() : 1;
                full = cost > budget || piece.size() > available - result.mText.size();
                if (!full) {
                    result.mText.append(piece);
                    budget -= cost;
                }
            }
            position += units;
            if (position <= start) result.mAnchor = result.mText.size();
            if (position <= end) result.mCaret = result.mText.size();
        }
        return result;
    }
    void EditBuffer::cancel() {
        this->mPending.reset();
    }
    std::string EditBuffer::display() const {
        if (!this->mPending) return this->mText;
        auto value = this->mText;
        const auto lo = std::min(this->mAnchor, this->mCaret), hi = std::max(this->mAnchor, this->mCaret);
        value.replace(lo, hi - lo, this->mPending->mText);
        return value;
    }
    std::size_t EditBuffer::anchor() const {
        return this->mPending ? std::min(this->mAnchor, this->mCaret) + this->mPending->mAnchor : this->mAnchor;
    }
    std::size_t EditBuffer::caret() const {
        return this->mPending ? std::min(this->mAnchor, this->mCaret) + this->mPending->mCaret : this->mCaret;
    }
    bool EditBuffer::insert(std::string_view input, const EditRules& rules, const UiBehaviourSwitches& switches) {
        auto value = this->prepare(input, 0, 0, rules, switches);
        this->cancel();
        if (!value || value->mText.empty()) return false;
        const auto lo = std::min(this->mAnchor, this->mCaret), hi = std::max(this->mAnchor, this->mCaret);
        const bool changed = this->mText.compare(lo, hi - lo, value->mText) != 0;
        this->mText.replace(lo, hi - lo, value->mText);
        this->mCaret = this->mAnchor = lo + value->mText.size();
        this->mColumn.reset();
        return changed;
    }
    void EditBuffer::compose(
        std::string_view input, std::uint32_t start, std::uint32_t length, const EditRules& rules,
        const UiBehaviourSwitches& switches
    ) {
        if (input.empty()) {
            this->cancel();
            return;
        }
        auto end = static_cast<std::uint64_t>(start) + length;
        this->mPending =
            this->prepare(input, start, static_cast<std::size_t>(std::min<std::uint64_t>(end, MaxBytes)), rules, switches);
    }
    bool EditBuffer::command(EditCommand command, const EditRules& rules, const UiBehaviourSwitches& switches) {
        this->cancel();
        auto lo = std::min(this->mCaret, this->mAnchor), hi = std::max(this->mCaret, this->mAnchor);
        const auto pos = this->mCaret;
        if (command.mAction != EditAction::Up && command.mAction != EditAction::Down) this->mColumn.reset();
        switch (command.mAction) {
        case EditAction::Cancel:
        case EditAction::Submit:
            return false;
        case EditAction::Enter:
            return rules.mNewline && this->insert("\n", rules, switches);
        case EditAction::SelectAll:
            this->mAnchor = 0;
            this->mCaret = this->mText.size();
            return false;
        case EditAction::Delete:
        case EditAction::Backspace:
            if (lo == hi) {
                if (command.mAction == EditAction::Delete)
                    hi = nextUtf8Offset(this->mText, hi);
                else
                    lo = previousUtf8Offset(this->mText, lo);
            }
            this->mText.erase(lo, hi - lo);
            this->mAnchor = this->mCaret = lo;
            return lo != hi;
        case EditAction::Left:
            this->mCaret = !command.mExtend && lo != hi ? lo : previousUtf8Offset(this->mText, pos);
            break;
        case EditAction::Right:
            this->mCaret = !command.mExtend && lo != hi ? hi : nextUtf8Offset(this->mText, pos);
            break;
        case EditAction::Home:
            this->mCaret = lineStart(this->mText, pos);
            break;
        case EditAction::End:
            this->mCaret = lineEnd(this->mText, pos);
            break;
        case EditAction::Up:
        case EditAction::Down: {
            const auto start = lineStart(this->mText, pos), end = lineEnd(this->mText, pos);
            if (!this->mColumn) this->mColumn = utf8Characters(std::string_view(this->mText).substr(start, pos - start));
            auto target = start;
            if (command.mAction == EditAction::Up) {
                if (!start) break;
                target = lineStart(this->mText, start - 1);
            } else {
                if (end == this->mText.size()) break;
                target = end + 1;
            }
            const auto limit = lineEnd(this->mText, target);
            for (std::size_t i{}; i < *this->mColumn && target < limit; ++i)
                target = nextUtf8Offset(this->mText, target);
            this->mCaret = target;
            break;
        }
        }
        if (!command.mExtend) this->mAnchor = this->mCaret;
        return false;
    }
} // namespace perlin::ui::engine::json
