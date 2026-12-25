#include "WardrobePanel.hpp"
#include "client/ui/PanelText.hpp"
#include "client/ui/TextFieldRuns.hpp"
#include "client/ui/TextEdit.hpp"
#include "client/systems/i18n/Lang.hpp"

namespace perlin::screen::wardrobe_ui {
    ui::SceneDoc Draw(int w, int h, const Layout& l, const Panel& p, const View& v,
                      const std::string& preview) {
        using namespace ui;
        using panel_text::Fit;
        using panel_text::Text;
        using i18n::TrOr;
        SceneDoc doc;
        doc.scene.theme = Theme::Options;
        SceneBuilder b(doc.scene.nodes);
        kit::Dim(b, w, h, 122);
        auto nameField = [&](int x, int y, int width) {
            size_t caret, first, last;
            TextEdit::Focused().State(p.editName, caret, first, last);
            auto face = draw::FaceFromFamily("minecraft", 8, false, false);
            const int shift = std::max(0, draw::StringWidth(face, p.editName.substr(0, caret)) + 7 - width);
            kit::Begin(b, x, y, width, 11, "clip");
            auto& label = kit::Label(b, -shift, 0, std::max(width, draw::StringWidth(face, p.editName) + 8),
                                     "", TextFieldRuns(p.editName, true), "6");
            label.h = 11;
            label.kind = SceneNode::Text;
            label.family = "minecraft-shadow";
            b.End();
        };
        auto button = [&](Rect r, std::string id, std::string label, bool off = false,
                          bool selected = false) -> SceneNode& {
            auto& node = kit::Button(b, id, r.x, r.y, r.w, kit::Plain(Fit(label, r.w - 6)), off);
            if (selected)
                node.cls += " latched";
            if (id == "tool0" || id == "confirm")
                node.cls += " danger";
            return node;
        };
        const auto& q = l.search;
        kit::Rect(b, q.x, q.y, q.w, 20, p.focused ? "#ffffff" : "#47494f");
        kit::Rect(b, q.x + 1, q.y + 1, q.w - 2, 18, "#0c0e11f2");
        bool prompt = p.search.empty() && !p.focused;
        Text(b, q.x + 7, q.y + 6, q.w - 65,
             prompt ? "Search skins and capes..." : TextFieldPlain(p.search, p.focused),
             prompt ? "#c0c2c6" : "#ffffff");
        Text(b, q.x + q.w - 53, q.y + 6, 46, p.search.empty() ? "Ctrl + F" : "Clear", "#b5b9c1", false, true);
        button(l.add, "import", p.tab == Tab::Capes ? "Import Cape" : "Import Skin");
        const std::string labels[] = {TrOr("perlin.wardrobe.skins", "Skins"),
                                      TrOr("perlin.wardrobe.capes", "Capes"), "Favorites"};
        for (int i = 0; i < 3; ++i) {
            auto r = l.tabs[i];
            auto& tab =
                button(r, "wardTab" + std::to_string(i), "", false, p.search.empty() && int(p.tab) == i);
            SceneBuilder content(tab.children);
            auto text = Fit(labels[i], r.w - 6);
            int width = draw::StringWidth(draw::FaceFromFamily("minecraft", 8, false, false), text);
            bool icon = width + 24 <= r.w;
            int x = (r.w - width - (icon ? 16 : 0)) / 2;
            if (icon)
                kit::Image(content, x, 3, 12, 12, "mchead:ward:tab" + std::to_string(i), "6");
            auto& n = kit::Label(content, x + (icon ? 16 : 0), 5, width + 2, "", kit::Plain(text), "6");
            n.kind = SceneNode::Text;
            n.family = "minecraft-shadow";
            n.h = 11;
        }
        const auto& a = l.list;
        const int ty = l.tools[0].y;
        Text(b, a.x + 2, ty + 1, a.w - 94, p.search.empty() ? labels[int(p.tab)] : "Results", "#ffffff",
             true);
        Text(b, a.x + 2, ty + 12, a.w - 94,
             v.position ? std::to_string(v.position) + " / " + std::to_string(v.total)
                        : std::to_string(v.total) + " items",
             "#ccd0d6");
        for (int i = 0; i < int(l.tools.size()); ++i) {
            auto tool = l.tools[i];
            bool off = (i == 0 && !v.canRemove) || (i == 3 && !v.canDownload);
            auto& control =
                button(tool, "tool" + std::to_string(i), "", off, p.menu == Menu::SortBy && i == 1);
            SceneBuilder content(control.children);
            kit::Image(content, 4, 3, 12, 12, "mchead:ward:tab" + std::to_string(i + 3), "6");
            if (off)
                kit::Rect(b, tool.x + 2, tool.y + 2, 16, 14, "#191b1e98", "7");
        }
        int width = a.w - 9;
        kit::Begin(b, a.x + 2, a.y + 2, width, a.h - 4, "clip");
        if (v.rows.empty())
            Text(b, 6, 10, width - 10, p.search.empty() ? "No favorites yet" : "No matches", "#b5b9c1");
        for (int i = 0; i < int(v.rows.size()); ++i) {
            const auto& row = v.rows[i];
            int y = row.y - int(p.scroll);
            if (!row.heading.empty() && y > 0 && y - 17 < a.h - 4) {
                int tw =
                    draw::StringWidth(draw::FaceFromFamily("minecraft-five", 8, false, false), row.heading);
                Text(b, 2, y - 12, width - 4, row.heading, "#ffffff", true);
                if (tw + 12 < width)
                    kit::Rect(b, tw + 9, y - 9, width - tw - 9, 1, "#ffffff38");
            }
            if (y + row.extent <= 0 || y >= a.h - 4)
                continue;
            if (row.NoCape()) {
                button({0, y, width, 20}, "noCape", row.label, false, row.selected);
                continue;
            }
            const int rh = row.extent - 3;
            kit::Rect(b, 0, y, width, rh, "#08090b");
            kit::Rect(b, 1, y + 1, width - 2, rh - 2,
                      row.selected   ? "#ffffff"
                      : v.hover == i ? "#adb2bc"
                                     : "#34363c");
            kit::Rect(b, 2, y + 2, width - 4, rh - 4,
                      row.selected   ? "#373a41"
                      : v.hover == i ? "#30333b"
                                     : "#17191ef5");
            int tw = row.cape && !row.path.empty() ? l.thumb * 10 / 16 : l.thumb;
            kit::Rect(b, 4, y + 3, l.thumb, l.thumb, "#090b1044");
            kit::Image(b, 4 + (l.thumb - tw) / 2, y + 3, tw, l.thumb, row.image);
            int tx = 9 + l.thumb;
            int mid = y + rh / 2;
            if (p.menu == Menu::Rename && p.editKey == row.key) {
                auto field = l.NameRect(y);
                field.x -= a.x + 2;
                kit::Rect(b, field.x, field.y, field.w, field.h, "#ffffff");
                kit::Rect(b, field.x + 1, field.y + 1, field.w - 2, field.h - 2, "#0c0e11");
                nameField(tx, mid - 11, field.w - 4);
            } else
                Text(b, tx, mid - 11, width - tx - (row.Editable() ? 40 : 23), row.label);
            if (row.Editable()) {
                if (v.hover == i && v.overEdit)
                    kit::Rect(b, width - 38, l.IconY(y) - 2, 16, 16, "#ffffff30");
                kit::Image(b, width - 36, l.IconY(y), 12, 12, "mchead:ward:tab7");
            }
            kit::Rect(b, tx, mid, width - tx - 7, 1, "#ffffff29");
            std::string resolution =
                row.width ? std::to_string(row.width) + " x " + std::to_string(row.height) : "";
            Text(b, tx, mid + 4, width - tx - 52,
                 row.cape   ? (row.path.empty() ? "Hidden" : "Cape")
                 : row.slim ? "Slim"
                            : "Classic",
                 "#b9bdc6");
            Text(b, width - 56, mid + 4, 49, resolution, "#d7d9df", false, true);
            if (v.hover == i && v.overStar)
                kit::Rect(b, width - 20, l.IconY(y) - 2, 16, 16, "#ffffff20");
            kit::Image(b, width - 18, l.IconY(y), 12, 12,
                       row.favorite ? "mchead:ward:gold" : "mchead:ward:gray");
        }
        b.End();
        if (v.bar.maxScroll > 0)
            kit::Rect(b, v.bar.x + 1, v.bar.thumbY, 4, v.bar.thumbH, "#858a92");
        if (l.drop.h) {
            auto r = l.drop;
            kit::Rect(b, r.x, r.y, r.w, r.h, "#10121690");
            for (int i = 0; i < r.w; i += 6)
                for (int j : {0, 19})
                    kit::Rect(b, r.x + i, r.y + j, std::min(4, r.w - i), 1, "#b3b6bf85");
            for (int i = 0; i < 20; i += 6)
                for (int j : {0, r.w - 1})
                    kit::Rect(b, r.x + j, r.y + i, 1, 3, "#b3b6bf85");
            auto label = p.tab == Tab::Capes ? "Drop cape files here or click to import"
                                             : "Drop skin files here or click to import";
            auto text = Fit(r.w < 230 ? "Drop PNG or click to import" : label, r.w - 24);
            int x =
                r.x +
                (r.w - 16 - draw::StringWidth(draw::FaceFromFamily("minecraft", 8, false, false), text)) / 2;
            kit::Image(b, x, r.y + 4, 12, 12, "mchead:ward:tab6");
            Text(b, x + 16, r.y + 6, r.w - 20, text);
        }
        auto r = l.preview;
        kit::Rect(b, l.stage.x, l.stage.y, l.stage.w, l.stage.h, "#090b102e");
        kit::Image(b, r.x, r.y, r.w, r.h, preview);
        std::string hint = p.message.empty() ? TrOr("perlin.wardrobe.drag", "Drag to rotate") : p.message;
        if (p.tab == Tab::Capes && p.message.empty() && !p.capeStatus.empty())
            hint = p.capeStatus;
        auto& note = kit::Label(b, l.stage.x, l.stage.y + l.stage.h - 13, l.stage.w, "clip",
                                kit::Plain(Fit(hint, l.stage.w - 4), "#c1c5cd"));
        note.kind = SceneNode::Text;
        note.h = 11;
        note.family = "minecraft-shadow";
        note.align = "center";
        auto model = v.model ? std::string(models[v.model]) : v.slim ? "Auto (Slim)" : "Auto (Classic)";
        auto& armButton = button(l.arms, "armModel", (l.arms.w < 158 ? "" : "Arm Model: ") + model);
        SceneBuilder arrow(armButton.children);
        for (int i = 0; i < 4; ++i)
            kit::Rect(arrow, l.arms.w - 14 + i, 8 + i, 7 - i * 2, 1, "#ffffff", "6");
        if (v.dirty)
            Text(b, l.list.x, l.footer[0].y + 6, l.footer[0].x - l.list.x - 4, "Unsaved changes");
        button(l.footer[0], "undo", "Undo", !v.dirty);
        button(l.footer[1], "apply", "Apply", !v.dirty);
        button(l.footer[2], "done", TrOr("gui.done", "Done"));
        if (v.toolHover >= 0 && p.menu == Menu::Closed) {
            const char* tips[] = {"Delete selected", "Sort collection",
                                  p.capeTarget ? "Import Java cape" : "Import Java skin", "Download skin"};
            kit::Begin(b, a.x + a.w - 104, ty + 21, 104, 18, "clip", "wardHint", "30");
            kit::Rect(b, 0, 0, 104, 18, "#09090cf8");
            Text(b, 5, 5, 94, tips[v.toolHover]);
            b.End();
        }
        if (p.menu == Menu::SortBy || p.menu == Menu::Arms) {
            const bool arms = p.menu == Menu::Arms;
            auto first = l.Choice(p.menu, 0);
            const int count = arms ? 3 : 4;
            kit::Begin(b, first.x, first.y, first.w, 18 * count, "clip", "choices", "30");
            kit::Rect(b, 0, 0, first.w, 18 * count, "#ffffff");
            for (int i = 0; i < count; ++i) {
                bool selected = i == (arms ? v.model : int(p.sort));
                kit::Rect(b, 1, i * 18 + int(i == 0), first.w - 2, 18 - int(i == 0 || i == count - 1),
                          i == v.choice ? "#454952"
                          : selected    ? "#343842"
                                        : "#16181d");
                Text(b, 6, i * 18 + 5, first.w - 12, arms ? models[i] : sorts[i]);
            }
            b.End();
        } else if (p.menu == Menu::Player || p.menu == Menu::Delete || p.menu == Menu::Edit) {
            const bool player = p.menu == Menu::Player;
            kit::Begin(b, 0, 0, w, h, "clip", "wardModal", "40");
            kit::Rect(b, 0, 0, w, h, "#05070ac7");
            auto d = l.dialog;
            kit::Rect(b, d.x, d.y, d.w, d.h, "#08090b");
            kit::Rect(b, d.x + 1, d.y + 1, d.w - 2, d.h - 2, "#4a4d55");
            kit::Rect(b, d.x + 2, d.y + 2, d.w - 4, d.h - 4, "#181a20");
            Text(b, d.x + 9, d.y + 10, d.w - 18,
                 player                 ? (p.capeTarget ? "Import Java cape" : "Import Java skin")
                 : p.menu == Menu::Edit ? (p.editModel ? "Edit skin" : "Edit cape")
                                        : "Delete from collection?",
                 "#ffffff", true);
            button(l.actions[0], "cancel", "Cancel");
            if (p.menu == Menu::Edit) {
                auto field = l.editField;
                kit::Rect(b, field.x, field.y, field.w, 20, "#ffffff");
                kit::Rect(b, field.x + 1, field.y + 1, field.w - 2, 18, "#0c0e11");
                nameField(field.x + 5, field.y + 6, field.w - 10);
                button(l.editStar, "favorite", p.editFavorite ? "Favorite: On" : "Favorite: Off");
                if (p.editModel)
                    button(l.editArms, "editArms", std::string("Arm Model: ") + models[p.armChoice]);
                button(l.actions[1], "resetName", "Reset Name");
                button(l.actions[2], "save", "Save");
            } else if (player) {
                auto input = l.input;
                kit::Rect(b, input.x, input.y, input.w, 20, "#ffffff");
                kit::Rect(b, input.x + 1, input.y + 1, input.w - 2, 18, "#0c0e11");
                Text(b, input.x + 6, input.y + 6, input.w - 12,
                     p.username.empty() ? "Enter Java Player Username" : TextFieldPlain(p.username, true),
                     p.username.empty() ? "#b9bdc6" : "#ffffff");
                button(l.find, "find", "Find", bool(p.lookup));
                if (p.ready) {
                    const auto& result = *p.lookup;
                    int x = d.x + 8, y = d.y + 51, w = d.w - 16;
                    kit::Rect(b, x, y, w, 50, "#08090b");
                    kit::Rect(b, x + 1, y + 1, w - 2, 48, "#373940");
                    kit::Rect(b, x + 2, y + 2, w - 4, 46, "#121419");
                    const int pw = result.cape ? 28 : 45;
                    kit::Image(b, x + 3 + (45 - pw) / 2, y + 3, pw, 45, "mchead:" + result.portrait);
                    Text(b, x + 54, y + 11, w - 80, p.username);
                    kit::Rect(b, x + 54, y + 24, w - 62, 1, "#ffffff29");
                    Text(b, x + 54, y + 30, w - 110,
                         result.cape   ? "Cape"
                         : result.slim ? "Slim"
                                       : "Classic",
                         "#b9bdc6");
                    Text(b, x + w - 60, y + 30, 52,
                         std::to_string(result.image.width) + " x " + std::to_string(result.originalHeight),
                         "#d7d9df", false, true);
                    kit::Image(b, l.star.x + 4, l.star.y + 2, 12, 12,
                               p.pin ? "mchead:ward:gold" : "mchead:ward:gray");
                    if (!p.lookupMessage.empty())
                        Text(b, x + 1, y + 52, w - 2, p.lookupMessage, "#ccd0d6");
                } else if (!p.lookupMessage.empty()) {
                    Text(b, d.x + 10, d.y + 52, d.w - 20, p.lookupMessage);
                }
                button(l.actions[1], "download", "Download PNG", !p.ready);
                button(l.actions[2], "collect", p.capeTarget ? "Add Cape" : "Add Skin", !p.ready);
            } else {
                for (const auto& row : v.rows)
                    if (row.key == p.confirmation)
                        Text(b, d.x + 10, d.y + 36, d.w - 20, row.label);
                Text(b, d.x + 10, d.y + 60, d.w - 20, "The local file will be renamed to .removed.",
                     "#b9bdc6");
                button(l.actions[2], "confirm", "Delete");
            }
            b.End();
        }
        return doc;
    }
}
