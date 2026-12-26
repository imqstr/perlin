#pragma once
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::screen::settings {
    // Breaks at spaces, and inside a word only when the word alone is too wide. Text that needs more lines
    // than allowed ends with "...".
    template <class Measure>
    std::vector<std::string> WrapLines(std::string_view text, int width, int limit, Measure&& measure) {
        const auto fits = [&](std::string_view part) {
            return measure(part) <= static_cast<float>(width);
        };
        const auto next = [&](size_t i) {
            do
                ++i;
            while (i < text.size() && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80);
            return i;
        };
        std::vector<std::string> lines;
        size_t start = 0;
        while (start < text.size()) {
            if (text[start] == ' ' || text[start] == '\n') {
                ++start;
                continue;
            }
            const size_t paragraph = std::min(text.find('\n', start), text.size());
            const auto rest = text.substr(start, paragraph - start);
            size_t end = paragraph;
            if (!fits(rest)) {
                size_t space = 0;
                for (size_t i = rest.find(' '); i != rest.npos && fits(rest.substr(0, i));
                     i = rest.find(' ', i + 1))
                    space = i;
                if (space) {
                    end = start + space;
                } else {
                    end = next(start);
                    while (end < paragraph && fits(text.substr(start, next(end) - start)))
                        end = next(end);
                }
            }
            std::string line(text.substr(start, end - start));
            start = end;
            if (static_cast<int>(lines.size()) + 1 >= limit &&
                text.find_first_not_of(" \n", start) != text.npos) {
                while (!line.empty() && !fits(line + "...")) {
                    while (line.size() > 1 && (static_cast<unsigned char>(line.back()) & 0xc0) == 0x80)
                        line.pop_back();
                    line.pop_back();
                }
                lines.push_back(line + "...");
                break;
            }
            while (!line.empty() && line.back() == ' ')
                line.pop_back();
            lines.push_back(std::move(line));
        }
        return lines;
    }

    // Decides which row shows its description.
    struct RowHint {
        using Clock = std::chrono::steady_clock;
        static constexpr auto delay = std::chrono::milliseconds(400);

        struct Pointer {
            std::string row; // the row with a description under the pointer, if any
            float x = 0, y = 0;
            int scroll = 0;
            bool touch = false;
            bool press = false, down = false;
            bool label = false;   // on the part of the row that is not its control
            bool whole = false;   // the row has no control: a tap runs it, only a hold explains it
            bool blocked = false; // a list is open, or something is being dragged
        };

        // Returns true when a touch on a row without a control ended as a tap, which then runs the row.
        bool Update(Clock::time_point now, const Pointer& p) {
            if (p.touch != touch) {
                *this = {};
                touch = p.touch;
            }
            return p.touch ? Touch(now, p) : Hover(now, p);
        }
        const std::string& Shown() const {
            static const std::string none;
            return visible ? row : none;
        }
        // The moment the shown row changes without any input.
        Clock::time_point Due() const {
            return !visible && !row.empty() ? since + delay : Clock::time_point::max();
        }
        void Hide() {
            row.clear();
            visible = false;
        }

    private:
        std::string row;
        Clock::time_point since{};
        float x = 0, y = 0;
        int scroll = 0;
        bool visible = false, touch = false, placed = false, moved = false;

        bool Hover(Clock::time_point now, const Pointer& p) {
            // A menu centers the pointer when it opens. That is not a hover.
            if (placed && (p.x != x || p.y != y))
                moved = true;
            placed = true;
            x = p.x;
            y = p.y;
            if (p.blocked || !moved || p.row.empty()) {
                Hide();
            } else if (p.row != row || p.scroll != scroll) {
                row = p.row;
                since = now;
                visible = false;
            } else if (now - since >= delay) {
                visible = true;
            }
            scroll = p.scroll;
            return false;
        }

        bool Touch(Clock::time_point now, const Pointer& p) {
            if (p.scroll != scroll || p.blocked)
                Hide();
            scroll = p.scroll;
            if (p.blocked)
                return false;
            if (p.press) {
                const bool again = visible && row == p.row;
                Hide();
                if (!p.label || p.row.empty() || again)
                    return false;
                row = p.row;
                since = now;
                visible = !p.whole;
                return false;
            }
            if (visible || row.empty())
                return false;
            if (p.row != row) {
                Hide();
            } else if (!p.down) {
                Hide();
                return true;
            } else if (now - since >= delay) {
                visible = true;
            }
            return false;
        }
    };

    struct HintBox {
        int x = 0, y = 0, w = 0, h = 0;
        std::vector<std::string> lines;
        static constexpr int padX = 8, padY = 7, line = 11, gap = 3, width = 240, narrow = 160;

        // Below the row, or above it when there is no room below: never on the row itself. `limit` is where
        // the controls of the rows start; the box leaves them free when that is wide enough to read.
        template <class Measure>
        static HintBox Place(std::string_view text, int rowTop, int rowBottom, int left, int limit,
                             int screenW, int screenH, int margin, Measure&& measure) {
            const int below = screenH - margin - (rowBottom + gap);
            const int above = rowTop - gap - margin;
            const int most = std::max(1, screenW - 2 * margin);
            const int side = std::max(below, above);
            HintBox box;
            for (int w : {std::clamp(limit - left, narrow, width), width, width * 4 / 3, most}) {
                box.w = std::min(w, most);
                box.lines = WrapLines(text, box.w - 2 * padX, 1000, measure);
                box.h = static_cast<int>(box.lines.size()) * line + 2 * padY - 2;
                if (box.h <= side)
                    break;
            }
            if (box.h > side) {
                const int room = std::max(1, (side - 2 * padY + 2) / line);
                box.lines = WrapLines(text, box.w - 2 * padX, room, measure);
                box.h = static_cast<int>(box.lines.size()) * line + 2 * padY - 2;
            }
            float longest = 0;
            for (const auto& s : box.lines)
                longest = std::max(longest, static_cast<float>(measure(s)));
            box.w = std::min(box.w, static_cast<int>(longest + 0.999f) + 2 * padX);
            box.x = std::clamp(left, margin, std::max(margin, screenW - margin - box.w));
            box.y = box.h <= below || below >= above ? rowBottom + gap : rowTop - gap - box.h;
            return box;
        }
    };
}
