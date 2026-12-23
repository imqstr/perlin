#include "PauseFrame.hpp"
#include "options/SettingsView.hpp"
#include "client/ui/ModCardLayout.hpp"
#include "client/ui/PanelText.hpp"
#include "client/ui/TextFieldRuns.hpp"
#include "client/ui/draw/SceneView.hpp"
#include "client/systems/resources/TextureLoader.hpp"
#include "util/Paths.hpp"
#include "util/Resources.hpp"

namespace perlin::screen {
    namespace {
        using namespace mod_panel;
        using ui::panel_text::Text;
        using ui::panel_text::Fit;
        namespace kit = ui::kit;
        constexpr const char* orders[] = {"Favorites first", "Z-A", "Enabled first", "A-Z"};
        void Stars(ui::UiAssets& assets) {
            if (assets.HasHead("ward:gold") && assets.HasHead("ward:gray"))
                return;
            std::string bytes;
            Texture t;
            if (!resources::Read("ui/wardrobe/favorites.png", bytes) ||
                !LoadTextureMemory(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size(), t))
                return;
            for (size_t j = 0; j < t.pixels.size(); j += 4)
                if (t.pixels[j] <= 71)
                    t.pixels[j + 3] = 0;
            assets.SetHead("ward:gold", t);
            for (size_t j = 0; j < t.pixels.size(); j += 4)
                std::fill_n(t.pixels.data() + j, 3, 104);
            assets.SetHead("ward:gray", std::move(t));
        }
        void Button(ui::SceneBuilder& b, Rect r, std::string id, std::string label, bool off = false,
                    bool selected = false) {
            kit::Button(b, id, r.x, r.y, r.w, kit::Plain(Fit(label, r.w - 6)), off);
            if (selected)
                kit::Rect(b, r.x + 1, r.y + 17, r.w - 2, 2, "#ffffff", "7");
        }
        void FrameBox(ui::SceneBuilder& b, Rect r, const char* color) {
            kit::Rect(b, r.x, r.y, r.w, r.h, "#08090b");
            kit::Rect(b, r.x + 1, r.y + 1, r.w - 2, r.h - 2, color);
        }
        void PrepareRows(OptionsModel& model, settings::View& v, const Layout& box) {
            v.mod = true;
            auto& l = v.layout;
            l.split = box.right - 5;
            l.top = box.body;
            l.control = std::min(210, box.width * 42 / 100);
            l.slider = l.control < 126 ? l.control : l.control - 63;
            const auto face = ui::draw::FaceFromFamily("minecraft", 8, false, false);
            for (auto& row : model.rows) {
                l.Add(row.header, !row.description.empty());
                row.stackCaption =
                    row.fraction >= 0 && ui::draw::StringWidth(face, row.value) > l.control - l.slider - 10;
                if (row.stackCaption)
                    l.height += 12;
                if (!row.icon.empty())
                    l.height += 9;
                int w = box.width - (row.toggle ? 34 : l.control) - (row.icon.empty() ? 29 : 60);
                auto& text = row.description;
                size_t start = 0;
                std::replace(text.begin(), text.end(), '\n', ' ');
                for (int n = 0; n < 3 && start < text.size(); ++n) {
                    const auto tail = std::string_view(text).substr(start);
                    if (ui::draw::ExactStringWidth(face, tail) <= w)
                        break;
                    size_t cut = 0;
                    for (auto i = tail.find(' '); i != tail.npos; i = tail.find(' ', i + 1)) {
                        if (ui::draw::ExactStringWidth(face, tail.substr(0, i)) > w)
                            break;
                        cut = i;
                    }
                    if (!cut)
                        break;
                    start += cut;
                    text[start++] = '\n';
                    l.height += 11;
                }
            }
        }
    }

    void PauseScreen::CloseModEditor() {
        auto& b = packUi.browser;
        if (!b.editing.empty()) {
            services.manager.SettingsClosed(b.editing);
            b.editing.clear();
        }
        b.Dismiss();
    }

    void PauseScreen::UpdateModPanel(PauseFrame& f, const PackMenuInput& in,
                                     const std::vector<const mods::ModInfo*>& shown,
                                     const std::vector<ui::ModEntry>& entries, int selected,
                                     const ui::ModDetail& detail) {
        using namespace mod_panel;
        auto& s = packUi.browser;
        auto& opts = services.options;
        auto& mm = services.manager;
        auto& search = packUi.modSearch;
        auto& scroll = packUi.modScroll;
        auto& offset = packUi.modDetailScroll;
        auto& id = packUi.modSelected;
        auto& hud = f.hud;
        const int w = f.guiW, h = f.guiH;
        const Layout l(w, h);
        const float x = in.gx, y = in.gy;
        bool click = in.click;
        leftDown = f.down;
        const auto* info = selected < 0 ? nullptr : shown[selected];
        const bool editor = detail.hasSettings && s.tab == Settings;
        if (!s.editing.empty() && (!editor || s.editing != id))
            CloseModEditor();
        if (!s.target.empty() && (!info || id != s.target || info->requested != s.requested))
            s.Dismiss();
        const auto favorite = [&](const std::string& key) {
            return std::ranges::find(opts.favoriteMods, key) != opts.favoriteMods.end();
        };
        OptionsModel model;
        settings::View v(w, h);
        v.down = f.down;
        if (editor) {
            s.editing = id;
            services.modRequest.settingsFor = id;
            packUi.modRowTips.clear();
            model.panel = true;
            BuildModSettingsOptions(model, f);
        }
        PrepareRows(model, v, l);
        auto& rows = model.rows;
        auto& layout = v.layout;
        const bool permissions = s.tab == Permissions;
        const bool access = permissions && info && info->requested;
        const Rect permissionButton{l.right + 7, l.bottom - 26, l.width - 14};
        std::string text;
        if (info && !editor) {
            if (permissions) {
                text = detail.permissions;
                if (text.empty())
                    text = "This mod requests no extra permissions.";
            } else if (s.tab == Details)
                text = detail.body;
            else
                text = entries[selected].desc + "\n\n" +
                       (info->needsApproval        ? "Review permissions to enable this mod."
                        : !info->enabled           ? "Enable this mod to use its settings."
                        : info->state == "loading" ? "Loading mod..."
                                                   : "This mod has no settings.");
        }
        // Measuring wrapped descriptions and long permission lists is independent of scrolling.
        if (s.measured != text || s.measuredWidth != l.width) {
            s.measured = text;
            s.measuredWidth = l.width;
            s.measuredHeight = int(std::ceil(ui::draw::MeasureWrappedTextHeight(
                                   ui::ParseFormatLines(text, ""), l.width - 24))) +
                               16;
        }
        const int textWidth = l.width - 24;
        const int content = editor ? layout.height : s.measuredHeight;
        const Rect list{l.margin, l.list, l.left, l.bottom - l.list - 2};
        const Rect body{l.right, l.body + 2, l.width, layout.viewport() - (access ? 27 : 0)};
        const Rect searchBox{l.margin, l.margin, l.end - l.margin};
        const int count = int(entries.size());
        if (count == 0)
            offset = 0;
        if (s.reveal && selected >= 0) {
            s.reveal = false;
            scroll = std::clamp(scroll, float(std::max(0, (selected + 1) * l.row - list.h)),
                                float(selected * l.row));
        }
        const int maxA = std::max(0, count * l.row - list.h), maxB = std::max(0, content - body.h);
        const auto listBar = [&] {
            return ui::MakeScrollbar(l.margin + l.left - 7, l.list, list.h, count * l.row, scroll, maxA);
        };
        const auto detailBar = [&] {
            return ui::MakeScrollbar(l.end - 7, body.y, body.h, content, offset, maxB);
        };
        const auto valid = [&](int i) {
            return i >= 0 && i < int(rows.size()) && rows[i].keywords == s.control;
        };
        if (s.dropdown >= 0 && (!valid(s.dropdown) || rows[s.dropdown].items.empty()))
            s.Dismiss();
        if (!f.down || !valid(s.drag))
            s.drag = -1;
        const bool free = s.popup == None && s.dropdown < 0;
        if (free && s.drag < 0) {
            if (list.Has(x, y))
                scroll -= in.wheel;
            if (body.Has(x, y))
                offset -= in.wheel;
        }
        scroll = std::clamp(scroll, 0.f, float(maxA));
        offset = std::clamp(offset, 0.f, float(maxB));
        const bool grabbed = free && (packUi.scrollA.Update(listBar(), x, y, click, f.down, scroll) ||
                                      packUi.scrollB.Update(detailBar(), x, y, click, f.down, offset));
        v.scroll = int(offset);
        v.bar = detailBar();
        const int hot =
            free && list.Has(x, y) && x < l.margin + l.left - 7 ? int(y - l.list + int(scroll)) / l.row : -1;
        if (body.Has(x, y) && x < l.end - 7 && free)
            for (int i = 0; i < int(rows.size()); ++i)
                if (y >= v.RowY(i) && y < v.RowY(i) + v.Height(i) && !rows[i].header)
                    v.hover = i;
        const Rect sortBox = l.SortBox();
        const Rect choices{l.margin + 4, sortBox.y + 20, l.left - 8, 72};
        const int sortHot = choices.Has(x, y) ? int(y - choices.y) / 18 : -1;
        const int dw = std::min(w - 14, 270);
        const Rect modal{(w - dw) / 2, (h - 84) / 2, dw, 84};
        const Rect cancel{modal.x + 7, modal.y + 57, (dw - 18) / 2},
            ok{cancel.x + cancel.w + 4, cancel.y, cancel.w};
        // Opening the OS folder or dismissing this panel on press would hide the depressed frame.
        if (click || (!f.down && s.held.w)) {
            Rect button{};
            const auto test = [&](Rect r) {
                if (r.Has(x, y))
                    button = r;
            };
            if (free) {
                for (int i = 0; i < 4; ++i)
                    test(l.Action(i));
                for (int i = 0; i < 3; ++i) {
                    test(l.Filter(i));
                    if (info)
                        test(l.Category(i));
                }
                if (access)
                    test(permissionButton);
            } else if (s.popup != None && s.popup != Sort) {
                test(cancel);
                test(ok);
            }
            click = s.ButtonClick(button, id, click, f.down);
        }
        auto ask = [&](Popup type) {
            s.popup = type;
            s.target = id;
            s.requested = info->requested;
        };
        auto changeTab = [&](int tab) {
            CloseModEditor();
            s.Select(tab);
            offset = 0;
        };
        auto close = [&] {
            CloseModEditor();
            s.focused = false;
        };
        if (s.popup == Sort) {
            if (click) {
                if (sortHot >= 0) {
                    s.sort = sortHot;
                    s.reveal = true;
                    scroll = 0;
                }
                s.Dismiss();
                return;
            }
        } else if (s.popup != None) {
            if (click && cancel.Has(x, y)) {
                s.Dismiss();
                return;
            }
            if (click && ok.Has(x, y)) {
                auto action = s.popup;
                s.Dismiss();
                if (action == Reset && editor)
                    mm.ResetSettings(id);
                if (action == Approve && info->needsApproval)
                    services.toggleMod(id);
                if (action == Revoke && !info->needsApproval) {
                    std::erase_if(opts.approvedMods, [&](const auto& a) {
                        return a.starts_with(id + "=");
                    });
                    if (std::ranges::find(opts.disabledMods, id) == opts.disabledMods.end())
                        opts.disabledMods.push_back(id);
                    mm.SetDisabled(opts.disabledMods);
                    mm.SetApproved(opts.approvedMods);
                    opts.Save();
                }
                optionsUi.signature.clear();
                return;
            }
        } else if (s.dropdown >= 0) {
            auto& row = rows[s.dropdown];
            int n = int(row.items.size());
            auto pop = settings::Popup::Place(body.y, body.y + body.h,
                                              v.RowY(s.dropdown) + v.Height(s.dropdown) / 2 - 10, 20, n,
                                              s.first - int(in.wheel / 10));
            v.dropX = v.ControlX();
            v.dropW = layout.control;
            v.dropY = pop.y;
            v.visible = pop.visible;
            s.first = pop.first;
            Rect menu{v.dropX, v.dropY, v.dropW, 18 * v.visible};
            auto bar =
                ui::MakeScrollbar(menu.x + menu.w - 6, menu.y, menu.h, 18 * n, s.first, n - v.visible, 4);
            if (menu.Has(x, y))
                v.hot = s.first + int(y - menu.y) / 18;
            if (!packUi.scrollB.Update(bar, x, y, click, f.down, s.first) && click) {
                if (v.hot >= 0 && row.select)
                    row.select(v.hot);
                s.Dismiss();
                return;
            }
        } else if (click && !grabbed) {
            s.focused = searchBox.Has(x, y);
            if (s.focused && x >= l.end - 50 && !search.empty()) {
                search.clear();
                scroll = 0;
                return;
            }
            if (l.Action(0).Has(x, y))
                OpenPackFolder(mm.Directory().empty() ? paths::DataDir() + "/mods" : mm.Directory());
            if (l.Action(3).Has(x, y)) {
                close();
                LeavePackMenu(f);
                return;
            }
            if (sortBox.Has(x, y)) {
                s.popup = Sort;
                return;
            }
            for (int i = 0; i < 3; ++i) {
                if (l.Filter(i).Has(x, y)) {
                    s.filter = i;
                    s.reveal = true;
                    scroll = 0;
                    return;
                }
                if (info && i != s.tab && l.Category(i).Has(x, y)) {
                    changeTab(i);
                    return;
                }
            }
            if (hot >= 0 && hot < count) {
                const auto& key = shown[hot]->name;
                if (x >= l.margin + l.left - 29 && y - (l.list + hot * l.row - int(scroll)) < 20) {
                    if (favorite(key))
                        std::erase(opts.favoriteMods, key);
                    else
                        opts.favoriteMods.push_back(key);
                    opts.Save();
                } else if (key != id) {
                    changeTab(Settings);
                    id = key;
                }
                return;
            }
            if (info) {
                if (l.Action(1).Has(x, y) && editor)
                    ask(Reset);
                if (l.Action(2).Has(x, y) && info->enabled) {
                    close();
                    mm.ReloadMod(id);
                    optionsUi.signature.clear();
                    return;
                }
                if (l.SwitchBox().Has(x, y)) {
                    if (info->needsApproval) {
                        if (permissions)
                            ask(Approve);
                        else
                            changeTab(Permissions);
                        return;
                    } else {
                        close();
                        services.toggleMod(id);
                        return;
                    }
                }
                if (access && permissionButton.Has(x, y))
                    ask(info->needsApproval ? Approve : Revoke);
            }
            if (v.hover >= 0 && editor) {
                auto& r = rows[v.hover];
                if (!r.locked) {
                    s.control = r.keywords;
                    if (r.fraction >= 0) {
                        if (x >= v.ControlX() && x <= v.ControlX() + layout.slider) {
                            s.drag = v.hover;
                            s.dragX = -1;
                        }
                    } else if (r.select && !r.items.empty()) {
                        s.dropdown = v.hover;
                        auto found = std::ranges::find(r.items, r.value);
                        s.first = found == r.items.end() ? 0 : std::max(0, int(found - r.items.begin()) - 2);
                        return;
                    } else if (r.apply) {
                        r.apply(0, true);
                        return;
                    }
                }
            }
        }
        if (s.drag >= 0 && f.down && s.dragX != x) {
            s.dragX = x;
            auto& row = rows[s.drag];
            if (row.fraction >= 0 && row.apply) {
                row.fraction = v.Fraction(x);
                row.apply(row.fraction, click);
            }
        }
        const bool caret =
            s.focused &&
            (std::chrono::duration_cast<std::chrono::milliseconds>(f.now.time_since_epoch()).count() / 500) %
                    2 ==
                0;
        std::string sig = "mods|" + search + "|" + id + "|" + text + "|" + detail.author + "|" + detail.body +
                          "|" + s.control;
        auto add = [&](auto n) {
            sig += '|';
            sig += std::to_string(n);
        };
        for (int n : {w,
                      h,
                      int(scroll),
                      int(offset),
                      hot,
                      v.hover,
                      v.hot,
                      s.filter,
                      s.sort,
                      int(s.popup),
                      s.tab,
                      s.dropdown,
                      s.first,
                      int(s.focused),
                      int(caret),
                      int(f.down),
                      int(editor),
                      int(info && info->needsApproval),
                      int(l.SwitchBox().Has(x, y)),
                      sortHot,
                      int(access),
                      int(detail.toggleEnabled)})
            add(n);
        for (int i = 0; i < count; i++) {
            sig += "|" + shown[i]->name + "|" + entries[i].name + "|" + entries[i].badge + "|" +
                   shown[i]->version + "|" + entries[i].icon;
            add(favorite(shown[i]->name));
        }
        for (auto& r : rows) {
            sig += "|" + r.label + "|" + r.value + "|" + r.description + "|" + r.icon;
            add(r.fraction);
            add(r.toggle);
            add(r.locked);
            add(r.action);
            add(r.header);
            for (auto& item : r.items)
                sig += "|" + item;
        }
        if (sig != optionsUi.signature || !hud.Overlay().HasOverlay()) {
            Stars(services.uiAssets);
            optionsUi.signature = std::move(sig);
            ui::SceneDoc doc;
            doc.scene.theme = ui::Theme::Options;
            ui::SceneBuilder b(doc.scene.nodes);
            kit::Dim(b, w, h, 122);
            kit::Rect(b, l.margin, l.margin, searchBox.w, 20, s.focused ? "#ffffff" : "#47494f");
            kit::Rect(b, l.margin + 1, l.margin + 1, searchBox.w - 2, 18, "#0c0e11f2");
            const bool prompt = search.empty() && !s.focused;
            Text(b, l.margin + 7, l.margin + 6, searchBox.w - 65,
                 prompt ? "Search all mods..." : ui::TextFieldPlain(search, caret),
                 prompt ? "#c0c2c6" : "#ffffff");
            Text(b, l.end - 53, l.margin + 6, 46, search.empty() ? "Ctrl + F" : "Clear", "#b5b9c1", false,
                 true);
            FrameBox(b, {l.margin, l.top, l.left, l.bottom - l.top}, "#121418ee");
            FrameBox(b, {l.right, l.top, l.width, l.bottom - l.top}, "#191b20ee");
            const char* filters[] = {"All", "Enabled", "Disabled"};
            const char* tabs[] = {"Settings", "Details", "Permissions"};
            for (int i = 0; i < 3; i++) {
                Button(b, l.Filter(i), "modFilter" + std::to_string(i), filters[i], false, s.filter == i);
                if (info)
                    Button(b, l.Category(i), "modTab" + std::to_string(i),
                           i == 2 && l.width < 200 ? "Access" : tabs[i], false, s.tab == i);
            }
            Text(b, l.margin + 6, l.list - 15, sortBox.x - l.margin - 9,
                 (l.left < 175     ? "Mods"
                  : search.empty() ? "Installed"
                                   : "Results") +
                     std::string(" (") + std::to_string(count) + ")",
                 "#c7cbd2", true);
            Text(b, sortBox.x, sortBox.y + 6, sortBox.w - 11,
                 s.sort == 0 && sortBox.w < 78 ? "Pinned" : orders[s.sort], "#c6c9ce", false, true);
            for (int j = 0; j < 4; ++j)
                kit::Rect(b, sortBox.x + sortBox.w - 8 + j, sortBox.y + 8 + j, 7 - j * 2, 1, "#c6c9ce");
            kit::Begin(b, list.x + 4, list.y, list.w - 12, list.h, "clip");
            if (count == 0)
                Text(b, 4, 8, list.w - 18,
                     search.empty() && !s.filter ? "No mods installed" : "No matching mods", "#bdc0c7");
            for (int i = std::max(0, int(scroll) / l.row); i < count; ++i) {
                const int cy = i * l.row - int(scroll), cw = list.w - 13;
                if (cy >= list.h)
                    break;
                const auto& entry = entries[i];
                kit::Rect(b, 0, cy, cw, 36, i == selected ? "#ffffff" : "#34363c");
                kit::Rect(b, 1, cy + 1, cw - 2, 34,
                          i == selected ? "#33363b"
                          : hot == i    ? "#272930"
                                        : "#101115");
                kit::Image(b, 4, cy + 4, 28, 28, entry.icon);
                auto& name =
                    kit::Label(b, 37, cy + 5, cw - 56, "clip nowrap ellipsis", kit::Formatted(entry.name));
                name.kind = ui::SceneNode::Text;
                name.h = 11;
                name.family = "minecraft-shadow";
                kit::Image(b, cw - 16, cy + 3, 12, 12,
                           favorite(shown[i]->name) ? "mchead:ward:gold" : "mchead:ward:gray");
                kit::Rect(b, 37, cy + 17, cw - 42, 1, "#ffffff24");
                kit::Rect(b, 37, cy + 25, 4, 4,
                          entry.badgeColor == ui::mod_badge::kRunning     ? "#99dc94"
                          : entry.badgeColor == ui::mod_badge::kAttention ? "#ffc56e"
                                                                          : "#91969e");
                const bool version = cw > 148 && entry.badge.size() < 14;
                Text(b, 45, cy + 23, cw - 50 - (version ? 40 : 0), entry.badge, "#ccd0d6");
                if (version)
                    Text(b, cw - 45, cy + 23, 40, shown[i]->version, "#b4b7bf", false, true);
            }
            b.End();
            auto bar = [&](const ui::Scrollbar& a) {
                if (a.maxScroll > 0)
                    kit::Rect(b, a.x + 1, a.thumbY, a.w - 2, a.thumbH, "#858a92");
            };
            bar(listBar());
            if (info) {
                const auto sw = l.SwitchBox();
                const int mid = sw.y + 10;
                const int icon = h < 235 ? 23 : 34;
                kit::Image(b, l.right + 7, mid - icon / 2, icon, icon, detail.icon);
                int tx = l.right + icon + 13;
                const bool full = l.width >= 300;
                int tw = sw.x - tx - (full ? 55 : 4);
                auto& title =
                    kit::Label(b, tx, mid - 11, tw, "clip nowrap ellipsis", kit::Formatted(detail.name));
                title.h = 11;
                title.kind = ui::SceneNode::Text;
                title.family = "minecraft-shadow";
                Text(b, tx, mid + 3, tw,
                     detail.author + (!detail.author.empty() && !detail.version.empty() ? "  /  " : "") +
                         detail.version,
                     "#b9bdc6");
                if (full)
                    Text(b, sw.x - 55, mid - 4, 50, info->enabled ? "Enabled" : "Disabled", "#ffffff", false,
                         true);
                settings::DrawSwitch(b, sw.x + 2, sw.y + 2, info->enabled, free && sw.Has(x, y), f.down);
                if (editor) {
                    settings::State drop;
                    drop.dropdown = s.dropdown;
                    drop.first = s.first;
                    settings::DrawRows(b, model, drop, v);
                } else {
                    kit::Begin(b, body.x, body.y, body.w - 7, body.h, "clip");
                    auto& label = kit::Label(b, 9, 6 - int(offset), textWidth, "wrap open clip",
                                             ui::ParseFormatLines(text, ""));
                    label.h = content;
                    b.End();
                    bar(detailBar());
                    if (access)
                        Button(b, permissionButton, "modAccess",
                               info->needsApproval ? "Allow & Enable" : "Revoke Access");
                }
            } else {
                Text(b, l.right + 10, l.top + 12, l.width - 20, "Mods", "#ffffff", true);
                Text(b, l.right + 10, l.top + 30, l.width - 20, "Select a mod to see its settings.",
                     "#b4b7bf");
            }
            Button(b, l.Action(0), "mdopen", l.button < 94 ? "Mods Folder" : "Open Mods Folder");
            Button(b, l.Action(1), "mdreset", l.button < 85 ? "Reset" : "Reset Settings", !editor);
            Button(b, l.Action(2), "mdreload", "Reload Mod", !detail.toggleEnabled || !info);
            Button(b, l.Action(3), "mddone", i18n::TrOr("gui.done", "Done"));
            if (s.popup == Sort) {
                kit::Begin(b, choices.x, choices.y, choices.w, choices.h, "clip", "modOrder", "30");
                for (int i = 0; i < 4; i++) {
                    kit::Rect(b, 0, i * 18, choices.w, 18,
                              i == sortHot  ? "#41454e"
                              : i == s.sort ? "#30343b"
                                            : "#191b21");
                    Text(b, 6, i * 18 + 5, choices.w - 12, orders[i]);
                    if (i == s.sort)
                        kit::Rect(b, 0, i * 18, 2, 18, "#ffffff");
                }
                b.End();
            } else if (s.popup != None) {
                kit::Begin(b, 0, 0, w, h, "clip", "modConfirm", "40");
                kit::Dim(b, w, h, 162);
                FrameBox(b, modal, "#191b21");
                Text(b, modal.x + 8, modal.y + 8, dw - 16,
                     s.popup == Reset     ? "Reset settings?"
                     : s.popup == Approve ? "Allow requested access?"
                                          : "Revoke access?",
                     "#ffffff", true);
                Text(b, modal.x + 8, modal.y + 24, dw - 16, detail.name);
                Text(b, modal.x + 8, modal.y + 38, dw - 16,
                     s.popup == Reset     ? "Restore this mod's default settings."
                     : s.popup == Approve ? "Enable this mod with the listed permissions."
                                          : "This will also disable the mod.",
                     "#c6c9d0");
                Button(b, cancel, "modCancel", "Cancel");
                Button(b, ok, "modConfirmAction",
                       s.popup == Reset     ? "Reset"
                       : s.popup == Approve ? "Allow & Enable"
                                            : "Revoke");
                b.End();
            }
            SubmitPackOverlay(hud, doc, "mods");
        }
        hud.Overlay().MouseMove(x, y);
        hud.UpdateOverlay(f.fbW, f.fbH, services.options.guiScale);
    }
}
