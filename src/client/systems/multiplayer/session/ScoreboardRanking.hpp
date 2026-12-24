#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <span>
#include <string_view>

namespace perlin::session {
    enum class ScoreTieBreak { PlayerName, EntryId };

    class ScoreboardRanking {
    public:
        struct Entry {
            std::string_view name;
            std::int32_t score;
            std::int64_t id;
        };

        constexpr ScoreboardRanking(bool descendingOrder, ScoreTieBreak order) noexcept
            : descending(descendingOrder), tieBreak(order) {}

        // Names borrow the server snapshot until the visible rows have been formatted.
        void consider(Entry entry) {
            if (count == capacity && !before(entry, rows.back())) {
                return;
            }
            const auto position = std::upper_bound(rows.begin(), rows.begin() + count, entry,
                                                   [this](const Entry& candidate, const Entry& current) {
                                                       return before(candidate, current);
                                                   });
            if (count < capacity) {
                ++count;
            }
            std::move_backward(position, rows.begin() + count - 1, rows.begin() + count);
            *position = entry;
        }

        [[nodiscard]] std::span<const Entry> visible() const noexcept {
            return {rows.data(), count};
        }

    private:
        [[nodiscard]] bool before(const Entry& left, const Entry& right) const {
            if (left.score != right.score) {
                return descending ? left.score > right.score : left.score < right.score;
            }
            if (tieBreak == ScoreTieBreak::EntryId) {
                return left.id < right.id;
            }
            return std::lexicographical_compare(left.name.begin(), left.name.end(), right.name.begin(),
                                                right.name.end(), [](unsigned char a, unsigned char b) {
                                                    return std::tolower(a) < std::tolower(b);
                                                });
        }

        static constexpr std::size_t capacity = 15;
        std::array<Entry, capacity> rows{};
        std::size_t count = 0;
        bool descending;
        ScoreTieBreak tieBreak;
    };
}
