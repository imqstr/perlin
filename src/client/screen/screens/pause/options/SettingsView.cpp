#include "SettingsView.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/Text.hpp"

namespace perlin::screen::settings {
    namespace {
        using namespace ui;
        std::string Fit(std::string text, int space, bool heading = false) {
            std::replace(text.begin(), text.end(), '\n', ' ');
            const auto face = draw::FaceFromFamily(heading ? "minecraft-five" : "minecraft", 8, false, false);
            if (draw::StringWidth(face, text) <= space)
                return text;
            const int limit = space - draw::StringWidth(face, "...");
            size_t end = 0;
            while (end < text.size()) {
                size_t next = end + 1;
                while (next < text.size() && (text[next] & 0xc0) == 0x80)
                    ++next;
                if (draw::ExactStringWidth(face, std::string_view(text).substr(0, next)) > limit)
                    break;
                end = next;
            }
            return text.substr(0, end) + "...";
        }
        void Text(SceneBuilder& b, int x, int y, int width, std::string text, const char* color = "#ffffff",
                  bool heading = false, bool right = false) {
            if (heading)
                for (char& c : text)
                    if (c >= 'a' && c <= 'z')
                        c -= 'a' - 'A';
            auto& n = kit::Label(b, x, y, width, "clip", kit::Plain(Fit(text, width, heading), color));
            n.kind = SceneNode::Text;
            n.h = 11;
            n.family = heading ? "minecraft-five" : "minecraft-shadow";
            n.align = right ? "right" : "left";
        }
        void Cap(SceneBuilder& b, int x, int y, int size, bool hover, bool pressed) {
            if (hover)
                kit::Rect(b, x - 1, y - 1, size + 2, size + 2, "#ffffff");
            kit::Rect(b, x, y, size, size, "#08090b");
            kit::Rect(b, x + 1, y + 1, size - 2, size - 2, "#646871");
            kit::Rect(b, x + 1, y + 1, size - 2, size - (pressed ? 2 : 4), "#e9ebef");
            kit::Rect(b, x + 2, y + 2, size - 4, size - (pressed ? 4 : 6),
                      pressed ? "#9ca1aa"
                      : hover ? "#ffffff"
                              : "#c7cbd2");
        }
        void Switch(SceneBuilder& b, int x, int y, bool on, bool hover, bool down) {
            kit::Rect(b, x, y + 1, 34, 14, "#08090b");
            kit::Rect(b, x + 1, y + 2, 32, 12, on ? "#edf1f7" : "#494c54");
            kit::Rect(b, x + 2, y + 3, 30, 10, on ? "#c3c9d2" : "#24272d");
            if (on)
                kit::Rect(b, x + 8, y + 5, 2, 6, "#14161b");
            else {
                kit::Rect(b, x + 22, y + 5, 6, 6, "#aeb3bf");
                kit::Rect(b, x + 23, y + 6, 4, 4, "#24272d");
            }
            Cap(b, x + (on ? 18 : 0), y, 16, hover, hover && down);
        }
        void Bar(SceneBuilder& b, const Scrollbar& bar) {
            if (bar.maxScroll <= 0)
                return;
            kit::Rect(b, bar.x, bar.top, bar.w, bar.h, "#101114");
            kit::Rect(b, bar.x + 1, bar.thumbY, bar.w - 2, bar.thumbH, "#858a92");
        }
    }

    ui::SceneDoc Draw(const OptionsModel& m, const State& state, const View& v, int w, int h,
                      const std::string& searchText) {
        using namespace ui;
        const auto& l = v.layout;
        SceneDoc doc;
        doc.scene.theme = Theme::Options;
        SceneBuilder b(doc.scene.nodes);
        kit::Dim(b, w, h, 122);
        const int width = l.right - l.left;
        kit::Rect(b, l.left, l.margin, width, 20, state.focused ? "#ffffff" : "#47494f");
        kit::Rect(b, l.left + 1, l.margin + 1, width - 2, 18, "#0c0e11f2");
        const bool prompt = state.search.empty() && !state.focused;
        Text(b, l.left + 7, l.margin + 6, width - 65, prompt ? "Search all settings..." : searchText,
             prompt ? "#c0c2c6" : "#ffffff");
        Text(b, l.right - 53, l.margin + 6, 46, state.search.empty() ? "Ctrl + F" : "Clear", "#b5b9c1", false,
             true);

        const int sideW = l.split - l.left;
        kit::Rect(b, l.left, l.top, sideW, l.bottom - l.top, "#08090b");
        kit::Rect(b, l.left + 1, l.top + 1, sideW - 2, l.bottom - l.top - 2, "#121418ee");
        kit::Begin(b, l.left + 1, l.top + 2, sideW - 7, l.viewport(), "clip");
        for (int i = 0; i < count; ++i) {
            const int y = l.nav[i] - v.side;
            if (y + 19 <= 0 || y - 19 >= l.viewport())
                continue;
            if (*categories[i].group)
                Text(b, 6, y - 13, sideW - 15, categories[i].group, "#b5b9c1", true);
            const bool selected = state.search.empty() && static_cast<int>(state.page) == i;
            if (selected || v.navHover == i)
                kit::Rect(b, 0, y, sideW - 7, 19, selected ? "#ffffff19" : "#ffffff0e");
            if (selected)
                kit::Rect(b, 0, y, 2, 19, "#ffffff");
            kit::Image(b, 5, y + 3, 12, 12, "mchead:settings:" + std::to_string(i));
            Text(b, 21, y + 5, sideW - 29, categories[i].name);
        }
        b.End();
        Bar(b, v.sideBar);
        const int start = l.split + 5, panelW = l.right - start;
        kit::Rect(b, start, l.top, panelW, l.bottom - l.top, "#08090b");
        kit::Rect(b, start + 1, l.top + 1, panelW - 2, l.bottom - l.top - 2, "#191b20ee");
        kit::Begin(b, start + 1, l.top + 2, panelW - 7, l.viewport(), "clip");
        const int rx = v.ControlX() - start - 1, end = panelW - 13;
        if (m.rows.empty())
            Text(b, 9, 12, end - 12, "No settings found", "#b5b9c1");
        const auto yes = options_detail::OnOff(true);
        const auto no = options_detail::OnOff(false);
        for (int i = 0; i < static_cast<int>(m.rows.size()); ++i) {
            const auto& r = m.rows[i];
            const int y = l.row[i] - v.scroll;
            const int height = (i + 1 < static_cast<int>(m.rows.size()) ? l.row[i + 1] : l.height) - l.row[i];
            if (y + height <= 0 || y >= l.viewport())
                continue;
            if (r.header) {
                Text(b, 7, y + 6, end - 8, r.label, "#ffffff", true);
                const int line =
                    14 + draw::StringWidth(draw::FaceFromFamily("minecraft-five", 8, false, false), r.label);
                if (end > line)
                    kit::Rect(b, line, y + 10, end - line, 1, "#ffffff20");
                continue;
            }
            const bool hover = i == v.hover && !r.locked;
            kit::Rect(b, 4, y, panelW - 14, height - 1,
                      r.selected ? "#34373e"
                      : hover    ? "#303339"
                                 : "#0b0c0f99");
            const int mid = y + height / 2;
            const bool toggle =
                r.toggle || (r.fraction < 0 && !r.action && !r.choice && (r.value == yes || r.value == no));
            const bool tools = r.clearKey || !r.icon.empty();
            const bool stack = tools && v.StackTools(bool(r.clearKey));
            const int ty = v.ToolY(y, height, bool(r.clearKey));
            const int textX = r.icon.empty() ? 9 : 40;
            const int textEnd = tools         ? (stack ? end
                                                       : end - (r.icon.empty()     ? v.ToolsWidth()
                                                                : r.packIndex >= 0 ? View::packTools
                                                                                   : View::packButton))
                                : r.selection ? end - (r.configure ? 78 : 16)
                                : toggle      ? end - 34
                                : r.value.empty() && r.fraction < 0 ? end
                                                                    : rx;
            const int textWidth = textEnd - textX - 5;
            const int center = mid - (stack ? 11 : 0);
            if (!r.icon.empty())
                kit::Image(b, 9, center - 13, 26, 26, r.icon);
            std::string title = r.packIndex < 0 ? r.label : std::to_string(r.packIndex + 1) + ". " + r.label;
            Text(b, textX, r.description.empty() ? center - 4 : y + 6, textWidth, title,
                 r.locked ? "#92959d" : "#ffffff");
            if (!r.description.empty()) {
                size_t start = 0;
                for (int line = 0; line < 4; ++line) {
                    auto next = r.description.find('\n', start);
                    Text(b, textX, y + 19 + 11 * line, textWidth, r.description.substr(start, next - start),
                         "#b2b6bd");
                    if (next == std::string::npos)
                        break;
                    start = next + 1;
                }
            }
            if (r.selection) {
                if (r.configure)
                    kit::Button(b, "configure" + std::to_string(i), end - 78, mid - 10, 58,
                                kit::Plain("Settings"), false);
                kit::Rect(b, end - 12, mid - 6, 12, 12, "#a4a9b4");
                kit::Rect(b, end - 11, mid - 5, 10, 10, "#111318");
                if (r.selected) {
                    kit::Rect(b, end - 9, mid - 3, 6, 6, "#ffffff");
                    kit::Rect(b, 4, y, 2, height - 1, "#ffffff");
                }
                continue;
            }
            if (tools) {
                auto button = [&](int offset, int size, std::string label, bool disabled) {
                    kit::Button(b, "tool" + std::to_string(i) + "_" + std::to_string(offset), end - offset,
                                ty, size, kit::Plain(Fit(label, size - 4)), disabled);
                };
                if (r.clearKey) {
                    button(v.ToolsWidth(), v.BindingWidth(), r.value, false);
                    button(v.ActionStep() + v.ActionWidth(), v.ActionWidth(), "Clear", r.value == "Unbound");
                    button(v.ActionWidth(), v.ActionWidth(), "Reset", !r.resetKey);
                } else {
                    if (r.packIndex >= 0 && r.packIndex < state.MovableCount()) {
                        for (int d = 0; d < 2; d++) {
                            int offset = View::packTools - d * View::packStep;
                            bool disabled = d ? r.packIndex + 1 >= state.MovableCount() : r.packIndex == 0;
                            button(offset, 18, "", disabled);
                            for (int j = 0; j < 5; ++j)
                                kit::Rect(b, end - offset + 8 - j, ty + 9 + (d ? 2 - j : j - 2), 1 + j * 2, 1,
                                          disabled ? "#92969e" : "#ffffff", "6");
                            kit::Rect(b, end - offset + 7, ty + (d ? 5 : 11), 3, 3,
                                      disabled ? "#92969e" : "#ffffff", "6");
                        }
                        if (state.packDrag == r.packIndex || (state.packDrag >= 0 && hover))
                            kit::Rect(b, 4, y, 2, height - 1, "#ffffff");
                    }
                    button(View::packButton, View::packButton, r.value, r.locked);
                }
                continue;
            }
            if (r.fraction >= 0) {
                const int track = mid + (r.stackCaption ? 6 : 0);
                const int fill = int(std::lround(std::clamp(r.fraction, 0.f, 1.f) * (l.slider - 12)));
                const int offset = r.stackCaption ? 0 : l.slider + 10;
                Text(b, rx + offset, mid - (r.stackCaption ? 14 : 4), l.control - offset, r.value, "#ffffff",
                     false, true);
                kit::Rect(b, rx, track - 3, l.slider, 6, "#08090b");
                kit::Rect(b, rx + 1, track - 2, l.slider - 2, 4, "#51555e");
                kit::Rect(b, rx + 2, track - 1, l.slider - 4, 2, "#343841");
                kit::Rect(b, rx + 1, track - 2, fill + 5, 4, r.locked ? "#747881" : "#ebeef2");
                kit::Rect(b, rx + 2, track - 1, fill + 4, 2, r.locked ? "#585b62" : "#aeb5bf");
                for (int tick = 1; tick < r.stops - 1; ++tick)
                    kit::Rect(b, rx + 5 + (l.slider - 12) * tick / (r.stops - 1), track - 2, 2, 4, "#101114");
                Cap(b, rx + fill, track - 6, 12, hover, hover && v.down);
            } else if (toggle) {
                Switch(b, end - 34, mid - 8, r.value == yes, hover, v.down);
            } else if (!r.items.empty()) {
                const bool open = i == state.dropdown;
                kit::Rect(b, rx, mid - 10, l.control, 20, hover || open ? "#ffffff" : "#08090b");
                kit::Rect(b, rx + 1, mid - 9, l.control - 2, 18, "#464952");
                kit::Rect(b, rx + 2, mid - 8, l.control - 4, 16, "#22252b");
                Text(b, rx + 5, mid - 4, l.control - 22, r.value);
                for (int k = 0; k < 4; ++k)
                    kit::Rect(b, end - 13 + k, mid + (open ? 1 - k : k - 2), 7 - 2 * k, 1, "#ffffff");
            } else if (!r.value.empty()) {
                kit::Button(b, "choice" + std::to_string(i), rx, mid - 10, l.control,
                            kit::Plain(Fit(r.value, l.control - 8)), r.locked);
            }
        }
        b.End();
        Bar(b, v.bar);
        if (state.dropdown >= 0 && v.visible) {
            const auto& row = m.rows.at(state.dropdown);
            kit::Begin(b, v.dropX, v.dropY, v.dropW, v.visible * 18, "clip", "dropdown", "30");
            kit::Rect(b, 0, 0, v.dropW, v.visible * 18, "#08090b");
            for (int j = 0; j < v.visible; ++j) {
                const int index = state.first + j;
                const bool selected = row.items[index] == row.value;
                kit::Rect(b, 1, j * 18 + 1, v.dropW - 2, 17,
                          index == v.hot ? "#41454e"
                          : selected     ? "#30343b"
                                         : "#191b21");
                if (selected)
                    kit::Rect(b, 1, j * 18 + 1, 2, 17, "#ffffff");
                Text(b, 6, j * 18 + 5, v.dropW - 12, row.items[index]);
            }
            const int total = static_cast<int>(row.items.size());
            if (v.visible < total) {
                const int span = v.visible * 18;
                const int thumb = std::max(4, span * v.visible / total);
                kit::Rect(b, v.dropW - 4, (span - thumb) * state.first / (total - v.visible), 3, thumb,
                          "#a0a5ae");
            }
            b.End();
        }
        const bool back = (state.back || state.shaderEditor) && state.search.empty();
        kit::Button(b, "resetPage", l.left, l.footer, std::max(l.button, 62),
                    kit::Plain(back ? "Back" : "Reset Page"), !v.reset && !back);
        if (state.changed.any())
            kit::Button(b, "undo", l.right - 3 * l.button - 8, l.footer, l.button, kit::Plain("Undo"));
        kit::Button(b, "apply", l.right - 2 * l.button - 4, l.footer, l.button, kit::Plain("Apply"),
                    !state.changed.any());
        kit::Button(b, "done", l.right - l.button, l.footer, l.button, kit::Plain("Done"));
        return doc;
    }
}
