#include "client/systems/model/PauseNavigation.hpp"
#include "client/screen/screens/pause/PauseFrame.hpp"
#include "client/ui/TextFieldRuns.hpp"
#include "SettingsView.hpp"
#include "client/ui/draw/Text.hpp"

namespace perlin::screen {
    void PauseScreen::UpdateSettingsPanel(OptionsModel& m, PauseFrame& f) {
        using settings::Page;
        auto& [hud, live, fbW, fbH, now, preview, scale, guiW, guiH, mx, my, down, clickReady] = f;
        settings::View v(guiW, guiH);
        auto& l = v.layout;
        const auto face = ui::draw::FaceFromFamily("minecraft", 8, false, false);
        for (auto& r : m.rows) {
            l.Add(r.header, !r.description.empty());
            if (r.description.empty())
                continue;
            const int width = v.ControlX() - l.split - 20;
            std::replace(r.description.begin(), r.description.end(), '\n', ' ');
            if (ui::draw::StringWidth(face, r.description) <= width)
                continue;
            size_t split = 0;
            for (size_t i = r.description.find(' '); i != std::string::npos;
                 i = r.description.find(' ', i + 1)) {
                if (ui::draw::ExactStringWidth(face, std::string_view(r.description).substr(0, i)) > width)
                    break;
                split = i;
            }
            if (split) {
                r.description[split] = '\n';
                l.height += 11;
            }
        }

        const float x = mx / scale, y = my / scale;
        const bool click = down && !leftDown && clickReady;
        leftDown = down;
        const bool right = host.input.IsMouseDown(Mouse::Right);
        const bool edit = right && !optionsUi.rightDown && clickReady && !down;
        optionsUi.rightDown = right;
        if (!down) {
            optionsUi.drag = -1;
            panel.scrolling = 0;
        }
        const bool inside = y >= l.top + 2 && y < l.bottom - 2;
        const bool side = x >= l.left && x < l.split;
        const bool content = x >= l.split + 5 && x < l.right;
        if (inside && !down && (side || content))
            (side ? panel.sideScroll : optionsUi.scroll) -= host.inputManager.Scroll() * 22.f;

        auto scroll = [&](int id, int edge, int height, float& pos) {
            const float limit = std::max(0, height - l.viewport());
            pos = std::clamp(pos, 0.f, limit);
            auto bar = [&] {
                return ui::MakeScrollbar(edge - 6, l.top + 2, l.viewport(), height, pos, limit, 12, 5);
            };
            auto track = bar();
            if (click && track.Contains(x, y)) {
                panel.scrolling = id;
                panel.grab = track.Grab(y);
            }
            if (panel.scrolling == id) {
                pos = track.ScrollFor(y, panel.grab);
                track = bar();
            }
            return track;
        };
        v.sideBar = scroll(1, l.split, l.sideHeight, panel.sideScroll);
        v.bar = scroll(2, l.right, l.height, optionsUi.scroll);
        v.side = static_cast<int>(panel.sideScroll);
        v.scroll = static_cast<int>(optionsUi.scroll);
        if (inside && !panel.scrolling) {
            if (side && x < l.split - 6) {
                const int local = static_cast<int>(y) - l.top - 2 + v.side;
                for (int i = 0; i < settings::count; ++i)
                    if (local >= l.nav[i] && local < l.nav[i] + 19)
                        v.navHover = i;
            } else if (content && x < l.right - 6) {
                const int local = static_cast<int>(y) - l.top - 2 + v.scroll;
                if (local < l.height) {
                    int i = static_cast<int>(std::upper_bound(l.row.begin(), l.row.end(), local) -
                                             l.row.begin()) -
                            1;
                    if (i >= 0 && !m.rows[i].header)
                        v.hover = i;
                }
            }
        }
        v.reset = panel.search.empty() && panel.page != Page::World && panel.page != Page::Resources &&
                  panel.page != Page::Shaders && panel.page != Page::Storage && panel.page != Page::Bindings;
        if (click || edit) {
            optionsUi.typingRow = -1;
            panel.focused = click && y >= l.margin && y < l.margin + 20 && x >= l.left && x < l.right;
            if (panel.focused && x >= l.right - 53 && !panel.search.empty()) {
                panel.search.clear();
                optionsUi.scroll = 0;
            } else if (click && v.navHover >= 0) {
                panel.page = static_cast<Page>(v.navHover);
                panel.search.clear();
                optionsUi.scroll = 0;
            } else if (click && y >= l.footer && y < l.footer + 20) {
                auto button = [&](int start) {
                    return x >= start && x < start + l.button;
                };
                if (button(l.right - l.button)) {
                    services.options.Save();
                    view = pause_view::kMenu;
                    signature.clear();
                    optionsUi.signature.clear();
                    hud.Overlay().ClearOverlay();
                    return;
                }
                if (v.reset && x >= l.left && x < l.left + std::max(l.button, 62)) {
                    RestorePanelPage(panel.page, Options{}, f);
                    panel.changed.set(static_cast<size_t>(panel.page));
                } else if (panel.changed.any() && button(l.right - 2 * l.button - 4)) {
                    services.options.Save();
                    *panelSaved = services.options;
                    panel.changed.reset();
                } else if (panel.changed.any() && button(l.right - 3 * l.button - 8)) {
                    for (int i = 0; i < settings::count; ++i)
                        if (panel.changed.test(i))
                            RestorePanelPage(static_cast<Page>(i), *panelSaved, f);
                    panel.changed.reset();
                    services.options.Save();
                }
            } else if (v.hover >= 0) {
                auto& r = m.rows[v.hover];
                if (!r.locked && r.apply && (r.fraction < 0 || x >= v.ControlX())) {
                    if (edit && r.category != Page::World && r.fraction >= 0 && r.numericInput) {
                        optionsUi.typingRow = v.hover;
                        optionsUi.typingKey =
                            options_detail::PageKey(pause_view::kOptions, options_page::kMain);
                        optionsUi.typingText.clear();
                        optionsUi.typingCommit = false;
                    } else if (click) {
                        if (r.fraction >= 0) {
                            optionsUi.drag = v.hover;
                            panel.dragX = x;
                            optionsUi.dragLabel = r.label;
                        }
                        if (!r.action && r.category != Page::World &&
                            (r.reset || !r.value.empty() || r.fraction >= 0))
                            panel.changed.set(static_cast<size_t>(r.category));
                        r.apply(v.Fraction(x), true);
                    }
                }
            }
        } else if (down && optionsUi.drag >= 0 && x != panel.dragX) {
            panel.dragX = x;
            m.rows[optionsUi.drag].apply(v.Fraction(x), false);
        }

        if (view != pause_view::kOptions || optionsUi.page != options_page::kMain || optionsUi.touchEditing ||
            !IsOpen()) {
            optionsUi.drag = -1;
            optionsUi.signature.clear();
            return;
        }
        const std::string input = ui::TextFieldPlain(panel.search, panel.focused);
        std::string key = "panel|" + input;
        for (int val : {guiW, guiH, v.scroll, v.side, v.hover, v.navHover, static_cast<int>(panel.page),
                        int(panel.changed.any()), int(panel.focused)})
            key += "|" + std::to_string(val);
        for (const auto& r : m.rows)
            key += "|" + r.label + "|" + r.description + "|" + r.value + (r.locked ? "-" : "+") +
                   std::to_string(r.fraction);
        if (key != optionsUi.signature || !hud.Overlay().HasOverlay()) {
            optionsUi.signature = std::move(key);
            SubmitPackOverlay(hud, settings::Draw(m, panel, v, guiW, guiH, input), "settings");
        }
        hud.Overlay().MouseMove(x, y);
        hud.UpdateOverlay(fbW, fbH, services.options.guiScale);
    }
}
