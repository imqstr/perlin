#include "client/ui/ModScreen.hpp"
#include "client/ui/ModCardLayout.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/SceneView.hpp"
#include "client/ui/draw/Text.hpp"
#include "client/ui/Scrollbar.hpp"
#include "client/ui/TextFieldRuns.hpp"

#include <algorithm>
#include <cmath>

namespace perlin::ui {
    namespace {
        SceneNode& ModButton(SceneBuilder& b, const std::string& id, float x, float y, float w,
                             const std::string& label, bool off) {
            auto& n = kit::Button(b, id, x, y, w, kit::Plain(label), off);
            n.cls += " ellipsis";
            return n;
        }

        SceneNode& Text(SceneBuilder& b, float x, float y, float w, const std::string& text, const char* cls,
                        const char* color = nullptr, bool center = false) {
            std::string classes = std::string("t clip") + (*cls ? std::string(" ") + cls : std::string()) +
                                  (center ? " c" : "");
            return kit::Label(b, x, y, w, classes, kit::Formatted(text, color ? color : ""));
        }

        void ModIcon(SceneBuilder& b, const std::string& src, float x, float y, float s) {
            if (src.empty())
                kit::Box(b, x, y, s, s, "noicon");
            else
                kit::Image(b, x, y, s, s, src);
        }

        void DrawScrollbar(SceneBuilder& b, float x, float top, float h, float content, float scroll,
                           float maxScroll) {
            if (maxScroll <= 0.0f)
                return;
            const auto bar = MakeScrollbar(x, top, h, content, scroll, maxScroll);
            kit::Box(b, bar.x, bar.top, bar.w, bar.h, "track");
            kit::Box(b, bar.x, bar.thumbY, bar.w, bar.thumbH, "thumb");
        }

        const char* BadgeColor(int badge) {
            switch (badge) {
            case mod_badge::kAttention:
                return "#ff5555";
            case mod_badge::kRunning:
                return "#55ff55";
            case mod_badge::kDisabled:
                return "#aaaaaa";
            default:
                return "#5555ff";
            }
        }

        float BadgeWidth(const std::string& text) {
            return std::ceil(
                       draw::ExactStringWidth(draw::FaceFromFamily("minecraft", 8, false, false), text)) +
                   8.0f;
        }

        void Badge(SceneBuilder& b, float x, float y, float w, const std::string& text, int color) {
            if (w < 8.0f)
                return;
            kit::Box(b, x, y - 1, w, 11, "badge", {}, "4");
            auto& label = kit::Label(b, x + 3, y, w - 6, "t clip ellipsis c nowrap",
                                     kit::Plain(text, BadgeColor(color)), "5");
            label.h = 9;
        }

        void ModHeader(SceneBuilder& b, float x, float y, float w, const std::string& name,
                       const std::string& badge, int badgeColor) {
            const auto layout = PlaceModHeader(x, w, badge.empty() ? 0.0f : BadgeWidth(badge));
            if (layout.titleW > 0) {
                auto& title = kit::Label(b, layout.titleX, y, layout.titleW, "t clip ellipsis nowrap",
                                         kit::Formatted(name), "4");
                title.h = 10;
            }
            if (layout.badgeW > 0)
                Badge(b, layout.badgeX, y, layout.badgeW, badge, badgeColor);
        }

        float EstimateWrapHeight(const std::string& text, float width) {
            struct WrapMeasurement {
                std::string text;
                float width = -1, height = 0;
            };
            static thread_local WrapMeasurement last;
            if (last.width != width || last.text != text) {
                last.text = text;
                last.width = width;
                last.height = draw::MeasureWrappedTextHeight(ParseFormatLines(text, ""), width);
            }
            return last.height;
        }
    }

    ModScreenLayout ComputeModScreenLayout(int rows, const ModDetail& detail, int guiW, int guiH) {
        ModScreenLayout layout;
        const float w = static_cast<float>(guiW);
        layout.leftW = std::floor((w - 24.0f) / 2.0f);
        layout.rightX = layout.leftX + layout.leftW + 8.0f;
        layout.rightW = w - layout.rightX - 8.0f;
        layout.listBottom = static_cast<float>(guiH) - 32.0f;
        layout.btnY = static_cast<float>(guiH) - 26.0f;
        layout.btnW = std::min(200.0f, w / 2.0f - 8.0f);
        layout.openX = w / 2.0f - 4.0f - layout.btnW;
        layout.doneX = w / 2.0f + 4.0f;
        layout.detailBtnY = 58.0f;
        if (detail.valid && detail.hasSettings) {
            layout.toggleW = std::floor((layout.rightW - 8.0f) / 3.0f);
            layout.toggleX = layout.rightX;
            layout.reloadX = layout.rightX + layout.toggleW + 4.0f;
            layout.reloadW = layout.toggleW;
            layout.settingsX = layout.reloadX + layout.reloadW + 4.0f;
            layout.settingsW = layout.rightX + layout.rightW - layout.settingsX;
        } else {
            layout.toggleW = std::floor((layout.rightW - 4.0f) / 2.0f);
            layout.toggleX = layout.rightX;
            layout.reloadX = layout.rightX + layout.toggleW + 4.0f;
            layout.reloadW = layout.rightW - layout.toggleW - 4.0f;
        }
        layout.detailTextTop = 82.0f;
        layout.detailTextBottom = layout.listBottom;
        layout.maxScroll = std::max(0.0f, static_cast<float>(rows) * layout.rowH + 4.0f -
                                              (layout.listBottom - layout.listTop));
        if (detail.valid) {
            layout.detailContentH = EstimateWrapHeight(detail.body, layout.rightW - 20.0f);
            layout.maxDetailScroll = std::max(0.0f, layout.detailContentH + 8.0f -
                                                        (layout.detailTextBottom - layout.detailTextTop));
        }
        return layout;
    }

    SceneDoc BuildModScreen(const std::vector<ModEntry>& rows, int selected, const ModDetail& detail,
                            const std::string& title, const std::string& search, bool caret,
                            const std::string& showing, const std::string& hint, const std::string& open,
                            const std::string& done, float scroll, float detailScroll, int guiW, int guiH) {
        const ModScreenLayout layout =
            ComputeModScreenLayout(static_cast<int>(rows.size()), detail, guiW, guiH);
        const float listH = layout.listBottom - layout.listTop;
        constexpr int backdropAlpha = 140;
        SceneDoc doc;
        doc.scene.theme = Theme::Menu;
        SceneBuilder b(doc.scene.nodes);
        kit::Dim(b, static_cast<float>(guiW), static_cast<float>(guiH), backdropAlpha);
        Text(b, layout.leftX, 6, layout.leftW, title, "", nullptr, true);
        kit::Box(b, layout.leftX, layout.searchY, layout.leftW, layout.searchH, "searchedge", {}, "3");
        kit::Box(b, layout.leftX + 1, layout.searchY + 1, layout.leftW - 2, layout.searchH - 2, "searchfill",
                 {}, "3");
        kit::Label(b, layout.leftX + 5, layout.searchY + 5, layout.leftW - 10, "t clip",
                   search.empty() ? kit::Plain(hint, "#808080") : TextFieldRuns(search, caret), "4");
        Text(b, layout.leftX, layout.searchY + layout.searchH + 6, layout.leftW, showing, "");
        kit::Begin(b, layout.leftX, layout.listTop, layout.leftW, listH, "panel");
        for (int i = 0; i < static_cast<int>(rows.size()); i++) {
            const float y = layout.RowY(i, scroll) - layout.listTop;
            if (y + layout.rowH < 0.0f || y > listH)
                continue;
            const ModEntry& entry = rows[static_cast<size_t>(i)];
            const float rowW = layout.leftW - 2.0f - (layout.maxScroll > 0 ? 8.0f : 0.0f);
            if (rowW < 48)
                continue;
            // Each card owns a clipping context, including its icon, title,
            // state badge and two-line description.
            kit::Begin(b, 1, y, rowW, 34, "clip");
            kit::Rect(b, 0, 0, rowW, 34, i == selected ? "#ffffffcf" : "#454545b0");
            kit::Rect(b, 1, 1, rowW - 2, 32, i == selected ? "#26374ae8" : "#181818db");
            kit::Box(b, 0, 0, rowW, 34, "prow", "md" + std::to_string(i));
            ModIcon(b, entry.icon, 4, 3, 28);
            ModHeader(b, 37, 3, rowW - 41, entry.name, entry.badge, entry.badgeColor);
            SceneNode& wrap = kit::Label(b, 37, 14, rowW - 41, "wrap clip", kit::Formatted(entry.desc), "2");
            wrap.h = 18;
            b.End();
        }
        DrawScrollbar(b, layout.leftW - 6.0f, 0, listH, static_cast<float>(rows.size()) * layout.rowH + 4.0f,
                      scroll, layout.maxScroll);
        b.End();
        if (detail.valid) {
            ModIcon(b, detail.icon, layout.rightX, 18, 32);
            ModHeader(b, layout.rightX + 36, 20, layout.rightW - 38, detail.name, detail.badge,
                      detail.badgeColor);
            kit::Label(b, layout.rightX + 36, 31, std::max(1.0f, layout.rightW - 38),
                       "t clip ellipsis nowrap g", kit::Formatted(detail.version))
                .h = 10;
            kit::Label(b, layout.rightX + 36, 42, std::max(1.0f, layout.rightW - 38),
                       "t clip ellipsis nowrap g", kit::Formatted(detail.author))
                .h = 10;
            ModButton(b, "mdtoggle", layout.toggleX, layout.detailBtnY - 1, layout.toggleW,
                      detail.toggleLabel, false);
            ModButton(b, "mdreload", layout.reloadX, layout.detailBtnY - 1, layout.reloadW,
                      detail.reloadLabel, !detail.toggleEnabled);
            if (detail.hasSettings)
                ModButton(b, "mdsettings", layout.settingsX, layout.detailBtnY - 1, layout.settingsW,
                          detail.settingsLabel, false);
            const float detailHeight = layout.detailTextBottom - layout.detailTextTop;
            kit::Begin(b, layout.rightX, layout.detailTextTop, layout.rightW, detailHeight, "panel");
            SceneNode& body = kit::Label(b, 6, 4.0f - detailScroll, layout.rightW - 20.0f, "wrap open clip",
                                         ParseFormatLines(detail.body, ""));
            body.h = std::round(layout.detailContentH + 9.0f);
            DrawScrollbar(b, layout.rightW - 6.0f, 0, detailHeight, layout.detailContentH + 8.0f,
                          detailScroll, layout.maxDetailScroll);
            b.End();
        }
        ModButton(b, "mdopen", layout.openX, layout.btnY, layout.btnW, open, false);
        ModButton(b, "mddone", layout.doneX, layout.btnY, layout.btnW, done, false);
        return doc;
    }

}
