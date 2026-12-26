#include "client/ui/PanelText.hpp"
#include "SettingsView.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/Text.hpp"

namespace perlin::screen::settings {
    namespace {
        using namespace ui;
        using ui::panel_text::Fit;
        using ui::panel_text::Text;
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
        // Eleven per line, without the gap under the last one.
        int TextHeight(const OptRow& r) {
            const int notes = int(r.noteLines.size());
            return int(r.titleLines.size()) * 11 - 3 + (notes ? 2 + notes * 11 : 0);
        }
        void Bar(SceneBuilder& b, const Scrollbar& bar) {
            if (bar.maxScroll <= 0)
                return;
            kit::Rect(b, bar.x, bar.top, bar.w, bar.h, "#101114");
            kit::Rect(b, bar.x + 1, bar.thumbY, bar.w - 2, bar.thumbH, "#858a92");
        }
    }

    void DrawSwitch(ui::SceneBuilder& b, int x, int y, bool on, bool hover, bool down) {
        Switch(b, x, y, on, hover, down);
    }
    int View::ControlLeft(const OptRow& r) const {
        const int end = layout.End();
        if (Tools(r))
            return Stacked(r)         ? end
                   : r.clearKey       ? end - ToolsWidth()
                   : Gear(r)          ? end - GearOffset(r)
                   : r.packIndex >= 0 ? end - packTools
                                      : end - packButton;
        if (r.selection)
            return end - (r.configure ? 78 : 16);
        if (Switch(r))
            return end - 34;
        return Whole(r) ? end : ControlX();
    }

    void View::Arrange(std::vector<OptRow>& rows) {
        const auto face = ui::draw::FaceFromFamily("minecraft", 8, false, false);
        const auto measure = [&](std::string_view text) {
            return ui::draw::ExactStringWidth(face, text);
        };
        for (auto& r : rows) {
            if (r.header) {
                layout.Add(true);
                continue;
            }
            const int width = ControlLeft(r) - TitleX(r) - (Whole(r) ? 0 : 8);
            r.titleLines =
                WrapLines(r.packIndex < 0 ? r.label : std::to_string(r.packIndex + 1) + ". " + r.label, width,
                          4, measure);
            r.noteLines = WrapLines(r.note, width, 4, measure);
            int needed = TextHeight(r) + layout.line - 15;
            if (!r.icon.empty())
                needed = std::max(needed, layout.mix(34, 40));
            if (Stacked(r))
                needed = std::max(needed, layout.line) + 22;
            r.stackCaption = r.fraction >= 0 && measure(r.value) > float(layout.control - layout.slider - 10);
            if (r.stackCaption)
                needed = std::max(needed, layout.line + 12);
            layout.Add(false, needed);
        }
        layout.tail = layout.inset;
        layout.height += layout.tail;
    }

    bool View::Explain(RowHint& state, const std::vector<OptRow>& rows, RowHint::Clock::time_point now,
                       RowHint::Pointer pointer) {
        if (hover >= 0 && !rows[hover].description.empty()) {
            const auto& r = rows[hover];
            pointer.row = r.Key();
            pointer.label = OnLabel(hover, r, pointer.x, pointer.y);
            pointer.whole = Whole(r) || r.selection;
        }
        pointer.scroll = scroll;
        const bool run = state.Update(now, pointer) && hover >= 0;
        hint = -1;
        const auto& shown = state.Shown();
        if (shown.empty())
            return run;
        if (pointer.row == shown) {
            hint = hover;
            return run;
        }
        for (int i = 0; i < int(rows.size()) && hint < 0; ++i)
            if (!rows[i].header && !rows[i].description.empty() && rows[i].Key() == shown)
                hint = i;
        return run;
    }

    void DrawRows(ui::SceneBuilder& b, const OptionsModel& m, const State& state, const View& v) {
        using namespace ui;
        const auto& l = v.layout;
        const int panelW = l.right - l.start;
        if (!v.mod) {
            kit::Rect(b, l.start, l.top, panelW, l.bottom - l.top, "#08090b");
            kit::Rect(b, l.start + 1, l.top + 1, panelW - 2, l.bottom - l.top - 2, "#191b20ee");
        }
        kit::Begin(b, l.start + 1, l.top + 2, panelW - 7, l.viewport(), "clip");
        const int ox = l.start + 1;
        const int left = l.TextX() - ox, end = l.End() - ox, rx = v.ControlX() - ox;
        const int fillW = end + l.pad - l.inset;
        if (m.rows.empty())
            Text(b, left, l.firstHead - 14, end - left, "No settings found", "#b5b9c1");
        for (int i = 0; i < static_cast<int>(m.rows.size()); ++i) {
            const auto& r = m.rows[i];
            const int y = l.row[i] - v.scroll;
            const int height = v.Height(i);
            if (y + height <= 0 || y >= l.viewport())
                continue;
            if (r.header) {
                Text(b, left, y + height - l.mix(12, 15), end - left, r.label, "#b5b9c1", true);
                continue;
            }
            const bool hover = i == v.hover && !r.locked;
            if (r.selected || hover)
                kit::Rect(b, l.inset, y, fillW, height, r.selected ? "#34373e" : "#2a2d33");
            const int mid = y + height / 2;
            const bool toggle = v.Switch(r);
            const bool tools = v.Tools(r);
            const bool stack = v.Stacked(r);
            const int ty = v.ToolY(y, height, bool(r.clearKey));
            const int center = mid - (stack ? 11 : 0);
            if (r.icon.starts_with("item:") && v.mod)
                kit::Item(b, left, center - 13, 26, 26, r.icon.substr(5));
            else if (!r.icon.empty())
                kit::Image(b, left, center - 13, 26, 26, r.icon);
            const int textX = v.TitleX(r) - ox, textWidth = v.ControlLeft(r) - ox - textX;
            int ly = center - TextHeight(r) / 2;
            for (const auto& line : r.titleLines) {
                Text(b, textX, ly, textWidth, line, r.locked ? "#92959d" : "#ffffff");
                ly += 11;
            }
            ly += 2;
            for (const auto& line : r.noteLines) {
                Text(b, textX, ly, textWidth, line, r.alert ? "#ffc56e" : "#b2b6bd");
                ly += 11;
            }
            if (r.selection) {
                if (r.configure)
                    kit::Button(b, "configure" + std::to_string(i), end - 78, mid - 10, 58,
                                kit::Plain("Settings"), false);
                kit::Rect(b, end - 12, mid - 6, 12, 12, "#a4a9b4");
                kit::Rect(b, end - 11, mid - 5, 10, 10, "#111318");
                if (r.selected) {
                    kit::Rect(b, end - 9, mid - 3, 6, 6, "#ffffff");
                    kit::Rect(b, l.inset, y, 2, height, "#ffffff");
                }
                continue;
            }
            if (tools) {
                auto button = [&](int offset, int size, std::string label, bool disabled) {
                    kit::Button(b, "tool" + std::to_string(i) + "_" + std::to_string(offset), end - offset,
                                ty, size, kit::Plain(Fit(label, size - 4)), disabled);
                };
                if (r.clearKey) {
                    // Only what can be done: a list of bindings is long enough without idle buttons. The
                    // binding lines up with the controls of the other rows.
                    button(v.BindingWidth(), v.BindingWidth(), r.value, false);
                    if (r.value != "Unbound")
                        button(v.BindingWidth() + v.ActionStep(), v.ActionWidth(), "Clear", false);
                    if (r.resetKey)
                        button(v.ToolsWidth(), v.ActionWidth(), "Reset", false);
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
                            kit::Rect(b, l.inset, y, 2, height, "#ffffff");
                    }
                    if (View::Gear(r)) {
                        const int offset = View::GearOffset(r);
                        button(offset, View::gear, "", false);
                        kit::Image(b, end - offset + 2, ty + 2, 16, 16, "textures/ui/settings_glyph_color_2x",
                                   "6");
                    }
                    button(View::packButton, View::packButton, r.value, r.locked);
                }
                continue;
            }
            if (v.mod && r.action) {
                kit::Button(b, "modAction" + std::to_string(i), rx, mid - 10, l.control, kit::Plain("Run"),
                            r.locked);
            } else if (r.fraction >= 0) {
                const int track = mid + (r.stackCaption ? 7 : 0);
                const int fill = int(std::lround(std::clamp(r.fraction, 0.f, 1.f) * (l.slider - 12)));
                const int offset = r.stackCaption ? 0 : l.slider + 10;
                Text(b, rx + offset, mid - (r.stackCaption ? 13 : 4), l.control - offset, r.value, "#ffffff",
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
                Switch(b, end - 34, mid - 8, r.value == options_detail::OnOff(true), hover, v.down);
            } else if (!r.items.empty()) {
                const bool open = i == state.dropdown;
                kit::Rect(b, rx, mid - 10, l.control, 20, hover || open ? "#ffffff" : "#08090b");
                kit::Rect(b, rx + 1, mid - 9, l.control - 2, 18, "#464952");
                kit::Rect(b, rx + 2, mid - 8, l.control - 4, 16, "#22252b");
                Text(b, rx + 6, mid - 4, l.control - 23, r.value);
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
            constexpr int step = Popup::step;
            const auto& row = m.rows.at(state.dropdown);
            kit::Begin(b, v.dropX, v.dropY, v.dropW, v.visible * step, "clip", "dropdown", "30");
            kit::Rect(b, 0, 0, v.dropW, v.visible * step, "#08090b");
            for (int j = 0; j < v.visible; ++j) {
                const int index = state.first + j;
                const bool selected = row.items[index] == row.value;
                kit::Rect(b, 1, j * step + (j ? 0 : 1), v.dropW - 2, step - (j ? 0 : 1),
                          index == v.hot ? "#41454e"
                          : selected     ? "#30343b"
                                         : "#191b21");
                if (selected)
                    kit::Rect(b, 1, j * step + 1, 2, step - 1, "#ffffff");
                Text(b, 8, j * step + 6, v.dropW - 14, row.items[index]);
            }
            const int total = static_cast<int>(row.items.size());
            if (v.visible < total) {
                const int span = v.visible * step;
                const int thumb = std::max(4, span * v.visible / total);
                kit::Rect(b, v.dropW - 4, (span - thumb) * state.first / (total - v.visible), 3, thumb,
                          "#a0a5ae");
            }
            b.End();
        }
    }

    void DrawHint(ui::SceneBuilder& b, const OptionsModel& m, const View& v, int w, int h) {
        using namespace ui;
        if (v.hint < 0)
            return;
        const auto& l = v.layout;
        const auto& r = m.rows[v.hint];
        const int top = std::clamp(v.RowY(v.hint), l.top, l.bottom);
        const int bottom = std::clamp(v.RowY(v.hint) + v.Height(v.hint), top, l.bottom);
        const auto face = draw::FaceFromFamily("minecraft", 8, false, false);
        const auto box = HintBox::Place(r.description, top, bottom, l.TextX() - HintBox::padX,
                                        v.ControlX() - 8, w, h, l.margin, [&](std::string_view text) {
                                            return draw::ExactStringWidth(face, text);
                                        });
        kit::Begin(b, box.x, box.y, box.w, box.h, "clip", "hint", "35");
        kit::Rect(b, 0, 0, box.w, box.h, "#08090b");
        kit::Rect(b, 1, 1, box.w - 2, box.h - 2, "#646871");
        kit::Rect(b, 2, 2, box.w - 4, box.h - 4, "#121418");
        for (size_t i = 0; i < box.lines.size(); ++i)
            Text(b, HintBox::padX, HintBox::padY + int(i) * HintBox::line, box.w - HintBox::padX,
                 box.lines[i], "#dfe1e6");
        b.End();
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
        kit::Rect(b, l.left, l.margin, width, l.search, state.focused ? "#ffffff" : "#08090b");
        kit::Rect(b, l.left + 1, l.margin + 1, width - 2, l.search - 2, "#121418ee");
        const bool prompt = state.search.empty() && !state.focused;
        const int sy = l.margin + l.search / 2 - 4;
        Text(b, l.left + l.pad, sy, width - 59 - 2 * l.pad, prompt ? "Search all settings..." : searchText,
             prompt ? "#c0c2c6" : "#ffffff");
        Text(b, l.right - 46 - l.pad, sy, 46, state.search.empty() ? "Ctrl + F" : "Clear", "#b5b9c1", false,
             true);

        const int sideW = l.split - l.left;
        kit::Rect(b, l.left, l.top, sideW, l.bottom - l.top, "#08090b");
        kit::Rect(b, l.left + 1, l.top + 1, sideW - 2, l.bottom - l.top - 2, "#121418ee");
        kit::Begin(b, l.left + 1, l.top + 2, sideW - 7, l.viewport(), "clip");
        for (int i = 0; i < count; ++i) {
            const int y = l.nav[i] - v.side;
            if (y + l.step <= 0 || y - l.step >= l.viewport())
                continue;
            if (*categories[i].group)
                Text(b, l.pad, y - l.mix(12, 14), sideW - l.pad - 8, categories[i].group, "#92959d", true);
            const bool selected = state.search.empty() && static_cast<int>(state.page) == i;
            if (selected || v.navHover == i)
                kit::Rect(b, 0, y, sideW - 7, l.step, selected ? "#ffffff19" : "#ffffff0e");
            if (selected)
                kit::Rect(b, 0, y, 2, l.step, "#ffffff");
            if (l.icons)
                kit::Image(b, l.pad, y + l.step / 2 - 6, 12, 12, "mchead:settings:" + std::to_string(i));
            Text(b, l.NavText(), y + l.step / 2 - 4, sideW - 8 - l.NavText(), categories[i].name);
        }
        b.End();
        Bar(b, v.sideBar);
        DrawRows(b, m, state, v);
        const bool back = (state.back || state.shaderEditor) && state.search.empty();
        kit::Button(b, "resetPage", l.left, l.footer, std::max(l.button, 62),
                    kit::Plain(back ? "Back" : "Reset Page"), !v.reset && !back);
        if (state.changed.any())
            kit::Button(b, "undo", l.right - 3 * l.button - 8, l.footer, l.button, kit::Plain("Undo"));
        kit::Button(b, "apply", l.right - 2 * l.button - 4, l.footer, l.button, kit::Plain("Apply"),
                    !state.changed.any());
        kit::Button(b, "done", l.right - l.button, l.footer, l.button, kit::Plain("Done"));
        DrawHint(b, m, v, w, h);
        return doc;
    }
}
