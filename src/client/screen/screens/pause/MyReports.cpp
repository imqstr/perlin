#include "client/screen/screens/pause/MyReports.hpp"
#include "client/screen/screens/books/BookLayout.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/ui/PanelText.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/Text.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace perlin::screen::my_reports {
    namespace {
        namespace kit = ui::kit;
        using report::Progress;
        using ui::panel_text::Text;

        constexpr float kLine = 10, kButton = 20, kGap = 6, kPadding = 5;
        constexpr float kWidest = 310, kMargin = 10, kHeading = 20, kReply = 80;
        constexpr size_t kNoteLines = 3;

        float Width(std::string_view text) {
            static const auto face = ui::draw::FaceFromFamily("minecraft", 8, false, false);
            return ui::draw::ExactStringWidth(face, text);
        }

        std::vector<std::string> Lines(const std::string& text, float width) {
            const auto wrapped = ui::booklayout::Wrap(
                book::Page{text}, width,
                [](const std::string& glyph, bool) {
                    return Width(glyph);
                },
                false);
            std::vector<std::string> lines;
            for (const auto& line : wrapped.lines)
                if (lines.size() < kNoteLines)
                    lines.push_back(text.substr(line.begin, line.end - line.begin));
            return lines;
        }

        struct Look {
            std::string text;
            const char* color;
        };

        Look LookOf(const report::Past& past, const report::Setup& setup) {
            if (past.deleting)
                return {i18n::TrOr("perlin.report.deleting", "Being deleted"), "#c0c2c6"};
            const bool idea = past.kind == report::Kind::Idea;
            switch (past.answer.progress) {
            case Progress::Working:
                return {i18n::TrOr("perlin.report.state.working", "Being worked on"), "#7fb8ff"};
            case Progress::NeedsInfo:
                return {i18n::TrOr("perlin.report.state.needsInfo", "We need to know more"), "#ffd35a"};
            case Progress::NotABug:
                return {i18n::TrOr("perlin.report.state.notABug", "Not a bug"), "#c0c2c6"};
            case Progress::Fixed:
                if (!report::HasFix(past, setup))
                    return {
                        idea ? i18n::TrOr("perlin.report.state.addedLater", "Added, update Perlin to get it")
                             : i18n::TrOr("perlin.report.state.fixedLater", "Fixed, update Perlin to get it"),
                        "#ffd35a"};
                return {idea ? i18n::TrOr("perlin.report.state.added", "Added")
                             : i18n::TrOr("perlin.report.state.fixed", "Fixed"),
                        "#80ff20"};
            case Progress::Sent:
                break;
            }
            return {i18n::TrOr("perlin.report.state.sent", "Arrived"), "#c0c2c6"};
        }

        float RoomForText(const Row& row, float width) {
            return width - 2 * kPadding - (row.canReply ? kReply + kPadding : 0) -
                   (row.canRemove ? kButton + kPadding : 0);
        }

        std::string DateOf(int64_t seconds) {
            const std::chrono::sys_seconds time{
                std::chrono::seconds(std::clamp<int64_t>(seconds, 0, 4102444800))};
            const std::chrono::year_month_day day{std::chrono::floor<std::chrono::days>(time)};
            char text[16];
            std::snprintf(text, sizeof(text), "%04d-%02u-%02u", static_cast<int>(day.year()),
                          static_cast<unsigned>(day.month()), static_cast<unsigned>(day.day()));
            return text;
        }

        std::string Heading(const std::vector<report::Past>& reports, bool news) {
            if (!news)
                return i18n::TrOr("perlin.report.mine", "My Reports");
            const bool fixed = std::ranges::all_of(reports, [](const report::Past& past) {
                return past.answer.progress == Progress::Fixed && past.kind != report::Kind::Idea;
            });
            if (!fixed)
                return i18n::TrOr("perlin.report.news", "News About Your Reports");
            return reports.size() == 1
                       ? i18n::TrOr("perlin.report.news.fixedOne", "Your issue has been fixed!")
                       : i18n::TrOr("perlin.report.news.fixed", "Your issues have been fixed!");
        }
    }

    Layout Arrange(int guiW, int guiH, const std::vector<report::Past>& reports, const report::Setup& setup,
                   float scroll, std::string_view asked) {
        Layout l;
        const float width = std::floor(std::min(kWidest, static_cast<float>(guiW) - 4 * kMargin));
        const float left = std::floor((static_cast<float>(guiW) - width) / 2);
        float content = 0;
        for (const report::Past& past : reports) {
            Row& row = l.rows.emplace_back();
            row.canRemove = !past.key.empty() && !past.deleting;
            row.asked = row.canRemove && past.id == asked;
            row.canReply = row.asked || (!past.deleting && (past.answer.progress == Progress::NeedsInfo ||
                                                            report::HasFix(past, setup)));
            const float text = RoomForText(row, width);
            if (!past.answer.note.empty())
                row.note = Lines(past.answer.note, text);
            const float height = 2 * kPadding + kLine * static_cast<float>(2 + row.note.size());
            row.frame = {left, content, width, height};
            row.remove = {left + width - kPadding - kButton, content + kPadding, kButton, kButton};
            const float right = row.canRemove ? row.remove.x : left + width;
            row.reply = {right - kPadding - kReply, content + kPadding, kReply, kButton};
            content += height + kGap;
        }
        content = std::max(content - kGap, 3 * kLine);

        const float most = static_cast<float>(guiH) - 4 * kMargin - kHeading - kGap - kButton;
        const float shown = std::floor(std::min(content, most));
        const float height = kHeading + shown + kGap + kButton;
        const float top = std::floor((static_cast<float>(guiH) - height) / 2);
        const float half = std::floor((width - kMargin) / 2);
        l.frame = {left - kMargin, top - kMargin, width + 2 * kMargin, height + 2 * kMargin};
        l.headingTop = top;
        l.list = {left, top + kHeading, width, shown};
        l.other = {left, top + height - kButton, half, kButton};
        l.close = {left + width - half, l.other.y, half, kButton};
        l.lastScroll = content - shown;
        l.scroll = std::clamp(scroll, 0.0f, l.lastScroll);
        for (Row& row : l.rows) {
            row.frame.y += l.list.y - l.scroll;
            row.reply.y += l.list.y - l.scroll;
            row.remove.y = row.reply.y;
        }
        return l;
    }

    Hit Find(const Layout& l, float x, float y) {
        if (l.close.Contains(x, y))
            return {Target::Close};
        if (l.other.Contains(x, y))
            return {Target::Other};
        if (l.list.Contains(x, y))
            for (size_t i = 0; i < l.rows.size(); ++i) {
                const Row& row = l.rows[i];
                if (row.canReply && row.reply.Contains(x, y))
                    return {row.asked ? Target::Delete : Target::Reply, i};
                if (row.canRemove && row.remove.Contains(x, y))
                    return {Target::Ask, i};
            }
        return {};
    }

    ui::SceneDoc Draw(const Layout& l, const std::vector<report::Past>& reports, const report::Setup& setup,
                      bool news, int guiW, int guiH, bool panel) {
        ui::SceneDoc doc;
        doc.scene.theme = ui::Theme::Options;
        ui::SceneBuilder scene(doc.scene.nodes);
        const auto frame = [&](const Box& box, const char* border, const char* inside) {
            kit::Rect(scene, box.x, box.y, box.w, box.h, border);
            kit::Rect(scene, box.x + 1, box.y + 1, box.w - 2, box.h - 2, inside);
        };
        const auto text = [&](float x, float y, float width, const std::string& line, const char* color) {
            Text(scene, static_cast<int>(x), static_cast<int>(y), static_cast<int>(width), line, color);
        };
        if (panel) {
            kit::Rect(scene, 0, 0, guiW, guiH, "#24262b", "-10000");
            frame(l.frame, "#08090b", "#191b20ee");
        } else {
            kit::Dim(scene, static_cast<float>(guiW), static_cast<float>(guiH), 128);
        }
        kit::Heading(scene, static_cast<float>(guiW), l.headingTop, Heading(reports, news));

        kit::Begin(scene, l.list.x, l.list.y, l.list.w, l.list.h, "clip");
        const auto inside = [&](Box box) {
            box.x -= l.list.x;
            box.y -= l.list.y;
            return box;
        };
        if (reports.empty())
            text(0, kLine, l.list.w, i18n::TrOr("perlin.report.none", "You have not reported anything yet."),
                 "#a0a0a0");
        for (size_t i = 0; i < l.rows.size(); ++i) {
            const Row& row = l.rows[i];
            const report::Past& past = reports[i];
            const Box box = inside(row.frame);
            if (box.y + box.h <= 0 || box.y >= l.list.h)
                continue;
            frame(box, panel ? "#47494f" : "#a0a0a0", panel ? "#0c0e11" : "#000000");
            const float x = box.x + kPadding;
            const float width = RoomForText(row, box.w);
            text(x, box.y + kPadding, width, past.title, "#ffffff");
            const Look look =
                row.asked ? Look{i18n::TrOr("perlin.report.delete.ask", "Delete it for good?"), "#ff5555"}
                          : LookOf(past, setup);
            const float state = std::min(width, std::ceil(Width(look.text)) + 1);
            text(x, box.y + kPadding + kLine, state, look.text, look.color);
            const std::string number = DateOf(past.sentAt) + "  " + past.id;
            if (state + kGap + Width(number) + 1 <= width)
                text(x + state + kGap, box.y + kPadding + kLine, width - state - kGap, number, "#8b8e96");
            for (size_t n = 0; n < row.note.size(); ++n)
                text(x, box.y + kPadding + kLine * static_cast<float>(2 + n), width, row.note[n], "#c0c2c6");
            const std::string index = std::to_string(i);
            if (row.canRemove) {
                const Box remove = inside(row.remove);
                kit::Button(scene, "reportremove" + index, remove.x, remove.y, remove.w, kit::Plain("X"));
            }
            if (!row.canReply)
                continue;
            const Box reply = inside(row.reply);
            const std::string label = row.asked ? i18n::TrOr("perlin.report.delete", "Delete")
                                      : past.answer.progress == Progress::NeedsInfo
                                          ? i18n::TrOr("perlin.report.answer", "Answer")
                                          : i18n::TrOr("perlin.report.stillBroken", "Still Broken");
            kit::Button(scene, "reportreply" + index, reply.x, reply.y, reply.w, kit::Plain(label));
        }
        scene.End();

        const std::string other = news ? i18n::TrOr("perlin.report.all", "All Reports")
                                       : i18n::TrOr("perlin.report.title", "Report Issues");
        kit::Button(scene, "reportother", l.other.x, l.other.y, l.other.w, kit::Plain(other));
        kit::Button(scene, "reportclose", l.close.x, l.close.y, l.close.w,
                    kit::Plain(i18n::TrOr("gui.done", "Done")));
        return doc;
    }
}
