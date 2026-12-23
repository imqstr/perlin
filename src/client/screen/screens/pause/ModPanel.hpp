#pragma once
#include <algorithm>
#include <string>

namespace perlin::screen::mod_panel {
    enum Tab { Settings, Details, Permissions };
    enum Popup { None, Sort, Approve, Revoke, Reset };
    struct Rect {
        int x, y, w, h = 20;
        bool Has(float a, float b) const {
            return a >= x && b >= y && a < x + w && b < y + h;
        }
    };
    struct State {
        int filter = 0, sort = 0, tab = Settings, drag = -1, dropdown = -1, first = 0;
        float dragX = -1;
        bool focused = false, reveal = true;
        std::string measured;
        int measuredWidth = 0, measuredHeight = 0;
        Popup popup = None;
        Rect held{};
        std::string heldMod;
        bool ButtonClick(Rect button, const std::string& id, bool press, bool down) {
            if (press) {
                held = button;
                heldMod = id;
                return !button.w;
            }
            if (down || !held.w)
                return false;
            const bool match = heldMod == id && held.x == button.x && held.y == button.y && held.w == button.w;
            held = {};
            return match;
        }
        std::string editing, target, control;
        unsigned requested = 0;
        void Dismiss() {
            held = {};
            popup = None;
            drag = dropdown = -1;
            control.clear();
            target.clear();
        }
        void Select(int next) {
            Dismiss();
            tab = next;
            focused = false;
        }
    };
    struct Layout {
        int margin, top, bottom, left, right, width, end, list, body, footer, button;
        static constexpr int row = 39;
        Layout(int w, int h) {
            margin = w >= 550 ? 12 : 5;
            top = margin + 25;
            footer = h - margin - 20;
            bottom = footer - 5;
            end = w - margin;
            left = std::max(125, (w - 2 * margin - 5) * 36 / 100);
            right = margin + left + 5;
            width = end - right;
            list = top + 47;
            body = top + (h < 235 ? 57 : 68);
            button = std::min(110, (w - 2 * margin - 12) / 4);
        }
        Rect Filter(int i) const {
            int n = (left - 6) / 3;
            return {margin + 4 + i * n, top + 4, n - 2};
        }
        Rect Category(int i) const {
            int n = (width - 8) / 3;
            return {right + 5 + i * n, body - 23, n - 2};
        }
        Rect Action(int i) const {
            return {i == 0 ? margin : end - button - (3 - i) * (button + 4), footer, button};
        }
        Rect SortBox() const {
            return {margin + left - std::min(89, left / 2) - 5, list - 21, std::min(89, left / 2)};
        }
        Rect SwitchBox() const {
            return {end - 44, top + (body - top - 22) / 2 - 10, 38};
        }
    };
    inline bool Before(int sort, bool aFav, bool bFav, bool aEnabled, bool bEnabled, const std::string& a,
                       const std::string& b) {
        if (sort == 0 && aFav != bFav)
            return aFav;
        if (sort == 2 && aEnabled != bEnabled)
            return aEnabled;
        return sort == 1 ? a > b : a < b;
    }
}
