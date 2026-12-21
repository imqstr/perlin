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
                while (next < text.size() && (text[next] & 0xc0) == 0x80) ++next;
                if (draw::ExactStringWidth(face, std::string_view(text).substr(0, next)) > limit) break;
                end = next;
            }
            return text.substr(0, end) + "...";
        }
        void Text(SceneBuilder& b, int x, int y, int width, std::string text,
                  const char* color = "#ffffff", bool heading = false, bool right = false) {
            if (heading)
                for (char& c : text)
                    if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
            auto& n = kit::Label(b, x, y, width, "clip", kit::Plain(Fit(text, width, heading), color));
            n.kind = SceneNode::Text;
            n.h = 11;
            n.family = heading ? "minecraft-five-shadow" : "minecraft-shadow";
            n.align = right ? "right" : "left";
        }
        void Switch(SceneBuilder& b, int x, int y, bool on, bool hover) {
            kit::Rect(b, x, y + 1, 32, 14, "#08090b");
            kit::Rect(b, x + 1, y + 2, 30, 12, on ? "#a9acb1" : "#41454b");
            kit::Rect(b, x + 2, y + 3, 28, 10, on ? "#ffffff" : "#292c31");
            if (on) kit::Rect(b, x + 7, y + 5, 2, 6, "#17181b");
            else {
                kit::Rect(b, x + 21, y + 5, 6, 6, "#b4bac3");
                kit::Rect(b, x + 22, y + 6, 4, 4, "#292c31");
            }
            x += on ? 16 : 0;
            kit::Rect(b, x, y, 16, 16, "#08090b");
            kit::Rect(b, x + 1, y + 1, 14, 14, "#717780");
            kit::Rect(b, x + 1, y + 1, 14, 12, hover ? "#ffffff" : "#e2e6eb");
            kit::Rect(b, x + 2, y + 2, 12, 10, hover ? "#dee1e6" : "#bfc4cb");
        }
        void Bar(SceneBuilder& b, const Scrollbar& bar) {
            if (bar.maxScroll <= 0) return;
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
        Text(b, l.right - 53, l.margin + 6, 46, state.search.empty() ? "Ctrl + F" : "Clear", "#b5b9c1", false, true);

        const int sideW = l.split - l.left;
        kit::Rect(b, l.left, l.top, sideW, l.bottom - l.top, "#08090b");
        kit::Rect(b, l.left + 1, l.top + 1, sideW - 2, l.bottom - l.top - 2, "#121418ee");
        kit::Begin(b, l.left + 1, l.top + 2, sideW - 7, l.viewport(), "clip");
        for (int i = 0; i < count; ++i) {
            const int y = l.nav[i] - v.side;
            if (y + 19 <= 0 || y - 19 >= l.viewport()) continue;
            if (*categories[i].group)
                Text(b, 6, y - 13, sideW - 15, categories[i].group, "#b5b9c1", true);
            const bool selected = state.search.empty() && static_cast<int>(state.page) == i;
            if (selected || v.navHover == i)
                kit::Rect(b, 0, y, sideW - 7, 19, selected ? "#ffffff19" : "#ffffff0e");
            if (selected) kit::Rect(b, 0, y, 2, 19, "#ffffff");
            Text(b, 6, y + 5, sideW - 14, categories[i].name);
        }
        b.End();
        Bar(b, v.sideBar);
        const int start = l.split + 5, panelW = l.right - start;
        kit::Rect(b, start, l.top, panelW, l.bottom - l.top, "#08090b");
        kit::Rect(b, start + 1, l.top + 1, panelW - 2, l.bottom - l.top - 2, "#191b20ee");
        kit::Begin(b, start + 1, l.top + 2, panelW - 7, l.viewport(), "clip");
        const int rx = v.ControlX() - start - 1, end = panelW - 13;
        if (m.rows.empty()) Text(b, 9, 12, end - 12, "No settings found", "#b5b9c1");
        const auto yes = options_detail::OnOff(true);
        const auto no = options_detail::OnOff(false);
        for (int i = 0; i < static_cast<int>(m.rows.size()); ++i) {
            const auto& r = m.rows[i];
            const int y = l.row[i] - v.scroll;
            const int height = (i + 1 < static_cast<int>(m.rows.size()) ? l.row[i + 1] : l.height) - l.row[i];
            if (y + height <= 0 || y >= l.viewport()) continue;
            if (r.header) {
                Text(b, 7, y + 6, end - 8, r.label, "#ffffff", true);
                const int line = 14 + draw::StringWidth(draw::FaceFromFamily("minecraft-five", 8, false, false), r.label);
                if (end > line) kit::Rect(b, line, y + 10, end - line, 1, "#ffffff20");
                continue;
            }
            const bool hover = i == v.hover && !r.locked;
            kit::Rect(b, 4, y, panelW - 14, height - 1, hover ? "#303339" : "#0b0c0f99");
            const int mid = y + height / 2;
            const bool toggle = r.toggle || (r.fraction < 0 && !r.action && !r.choice && (r.value == yes || r.value == no));
            const int textWidth = (toggle ? end - 34 : r.value.empty() && r.fraction < 0 ? end : rx) - 14;
            Text(b, 9, r.description.empty() ? mid - 4 : y + 6, textWidth, r.label,
                 r.locked ? "#858991" : "#ffffff");
            if (!r.description.empty()) {
                const auto newline = r.description.find('\n');
                Text(b, 9, y + 19, textWidth, r.description.substr(0, newline), "#b2b6bd");
                if (newline != std::string::npos)
                    Text(b, 9, y + 30, textWidth, r.description.substr(newline + 1), "#b2b6bd");
            }
            if (r.fraction >= 0) {
                const bool stack = draw::StringWidth(draw::FaceFromFamily("minecraft", 8, false, false),
                                                     r.value) > l.control - l.slider - 2;
                const int trackY = mid + (stack ? 5 : 0);
                const int fill = static_cast<int>(std::lround(std::clamp(r.fraction, 0.f, 1.f) * (l.slider - 7)));
                kit::Rect(b, rx, trackY - 3, l.slider, 6, "#060709");
                kit::Rect(b, rx + 1, trackY - 2, l.slider - 2, 4, "#30333a");
                kit::Rect(b, rx + 1, trackY - 2, fill + 2, 4, r.locked ? "#747881" : "#ffffff");
                kit::Rect(b, rx + fill, trackY - 6, 7, 12, "#060709");
                kit::Rect(b, rx + fill + 1, trackY - 5, 5, 10, "#969ba2");
                kit::Rect(b, rx + fill + 1, trackY - 5, 5, 8, hover ? "#ffffff" : "#d9dcdf");
                if (stack)
                    Text(b, rx, mid - 11, l.control, r.value, "#ffffff", false, true);
                else
                    Text(b, rx + l.slider + 2, mid - 4, l.control - l.slider - 2, r.value, "#ffffff", false, true);
            } else if (toggle) {
                Switch(b, end - 32, mid - 8, r.value == yes, hover);
            } else if (!r.value.empty()) {
                kit::Button(b, "choice" + std::to_string(i), rx, mid - 10, l.control,
                            kit::Plain(Fit(r.value, l.control - 8)), r.locked);
            }
        }
        b.End();
        Bar(b, v.bar);
        kit::Button(b, "resetPage", l.left, l.footer, std::max(l.button, 62), kit::Plain("Reset Page"), !v.reset);
        if (state.changed.any())
            kit::Button(b, "undo", l.right - 3*l.button - 8, l.footer, l.button, kit::Plain("Undo"));
        kit::Button(b, "apply", l.right - 2*l.button - 4, l.footer, l.button, kit::Plain("Apply"), !state.changed.any());
        kit::Button(b, "done", l.right - l.button, l.footer, l.button, kit::Plain("Done"));
        return doc;
    }
}
