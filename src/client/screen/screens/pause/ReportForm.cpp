#include "client/screen/screens/pause/ReportForm.hpp"
#include "client/screen/screens/books/BookLayout.hpp"
#include "client/systems/bindings/Keys.hpp"
#include "client/systems/i18n/Lang.hpp"
#include "client/ui/PanelText.hpp"
#include "client/ui/SceneKit.hpp"
#include "client/ui/draw/Text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace perlin::screen::report_form {
    namespace {
        namespace kit = ui::kit;
        using ui::panel_text::Text;

        constexpr float kLine = 10, kRow = 20, kGap = 6, kPadding = 5;
        constexpr float kWidest = 310, kMargin = 10, kHeading = 20, kMine = 76, kPrivacy = 56;
        constexpr float kSharingWidth = 110, kSharingPitch = 24;
        constexpr float kShortestDescription = 54, kTallestDescription = 114;
        constexpr float kUnlimited = 1e6f;
        constexpr std::array kFields{Field::Title, Field::Description, Field::Contact};
        struct SharingOption {
            const char* key;
            const char* english;
            bool report::Sharing::* field;
        };
        constexpr std::array kSharingOptions{
            SharingOption{"perlin.report.share.system", "System info", &report::Sharing::systemInfo},
            SharingOption{"perlin.report.share.log", "Attach perlin.log", &report::Sharing::log},
            SharingOption{"perlin.report.share.player", "Player name", &report::Sharing::playerName},
            SharingOption{"perlin.report.share.servers", "Server addresses",
                          &report::Sharing::serverAddresses},
            SharingOption{"perlin.report.share.chat", "Chat and commands", &report::Sharing::chatAndCommands},
        };

        bool SharingAvailable(size_t index, const report::Sharing& sharing, bool hasLog) {
            return index == 0 || (hasLog && (index == 1 || sharing.log));
        }

        float Width(std::string_view text) {
            static const auto face = ui::draw::FaceFromFamily("minecraft", 8, false, false);
            return ui::draw::ExactStringWidth(face, text);
        }

        ui::booklayout::Layout Wrap(const std::string& text, float width) {
            return ui::booklayout::Wrap(
                book::Page{text}, width,
                [](const std::string& glyph, bool) {
                    return Width(glyph);
                },
                false);
        }

        size_t LineOf(const ui::booklayout::Layout& wrapped, size_t caret) {
            const auto next =
                std::ranges::upper_bound(wrapped.lines, caret, {}, &ui::booklayout::Line::begin);
            return next == wrapped.lines.begin() ? 0 : static_cast<size_t>(next - wrapped.lines.begin()) - 1;
        }

        float OffsetX(const ui::booklayout::Layout& wrapped, size_t line, size_t caret) {
            float x = 0;
            for (size_t i = wrapped.lines[line].first; i < wrapped.lines[line].last; ++i)
                if (wrapped.glyphs[i].end <= caret)
                    x += wrapped.glyphs[i].width;
            return x;
        }

        size_t CaretAt(const ui::booklayout::Layout& wrapped, size_t line, float x) {
            const auto& row = wrapped.lines[line];
            for (size_t i = row.first; i < row.last; ++i) {
                const auto& glyph = wrapped.glyphs[i];
                if (x < glyph.width / 2)
                    return glyph.begin;
                x -= glyph.width;
            }
            const bool wraps = line + 1 < wrapped.lines.size() && wrapped.lines[line + 1].begin == row.end;
            return wraps && row.last > row.first ? wrapped.glyphs[row.last - 1].begin : row.end;
        }

        float ShiftX(const ui::booklayout::Layout& wrapped, size_t caret, float width) {
            return std::max(0.0f, OffsetX(wrapped, 0, caret) - (width - 2 * kPadding - 2));
        }

        size_t LimitOf(Field field) {
            return field == Field::Title         ? report::kTitleLimit
                   : field == Field::Description ? report::kDescriptionLimit
                                                 : report::kContactLimit;
        }

        std::vector<std::string> Lines(const std::string& text, float width) {
            std::vector<std::string> lines;
            for (const auto& line : Wrap(text, width).lines)
                lines.push_back(text.substr(line.begin, line.end - line.begin));
            return lines;
        }

        ui::SceneNode& Button(ui::SceneBuilder& scene, const char* id, const Box& box,
                              const std::string& label, bool off, const char* color = "") {
            return kit::Button(scene, id, box.x, box.y, box.w, kit::Plain(label, color), off);
        }

        const Box& BoxOf(const Layout& layout, Field field) {
            return field == Field::Title         ? layout.title
                   : field == Field::Description ? layout.description
                                                 : layout.contact;
        }

        std::string Placeholder(Field field, report::Kind kind) {
            switch (field) {
            case Field::Title:
                return i18n::TrOr("perlin.report.field.title", "Title");
            case Field::Contact:
                return i18n::TrOr("perlin.report.field.contact", "Discord name (optional)");
            default:
                return kind == report::Kind::Idea
                           ? i18n::TrOr("perlin.report.field.idea", "What would you like?")
                           : i18n::TrOr("perlin.report.field.bug", "What happened, and how can we see it?");
            }
        }

        void Frame(ui::SceneBuilder& scene, const Box& box, const char* border, const char* inside) {
            kit::Rect(scene, box.x, box.y, box.w, box.h, border);
            kit::Rect(scene, box.x + 1, box.y + 1, box.w - 2, box.h - 2, inside);
        }
    }

    Layout Arrange(int guiW, int guiH, const report::Setup& setup, bool sent, Field raised,
                   bool sharingOpen) {
        Layout l;
        l.hasLog = setup.hasLog;
        const float screen = static_cast<float>(guiH);
        const float width = std::floor(std::min(kWidest, static_cast<float>(guiW) - 4 * kMargin));
        const float left = std::floor((static_cast<float>(guiW) - width) / 2);
        const float half = std::floor((width - kMargin) / 2);
        const auto place = [&](float top, float height) {
            l.frame = {left - kMargin, top - kMargin, width + 2 * kMargin, height + 2 * kMargin};
            l.headingTop = top;
            const float buttons = top + height - kRow;
            l.close = {left, buttons, half, kRow};
            l.send = {left + width - half, buttons, half, kRow};
            l.privacy = {left, top - kGap, kPrivacy, kRow};
            if (setup.hasReports)
                l.mine = {left + width - kMine, top - kGap, kMine, kRow};
        };
        if (sent) {
            constexpr float height = kHeading + 4 * kLine + kGap + kMargin + kRow;
            place(std::floor((screen - height) / 2), height);
            l.noticeTop = l.headingTop + kHeading + kGap;
            return l;
        }

        if (sharingOpen) {
            const auto notice =
                setup.lastRunCrashed
                    ? i18n::TrOr("perlin.report.share.previous", "Log choices also apply to perlin.prev.log.")
                    : i18n::TrOr("perlin.report.share.version", "Perlin's version goes with every report.");
            l.notice = Lines(notice, width);
            const float height = kHeading + kSharingOptions.size() * kSharingPitch +
                                 kLine * static_cast<float>(l.notice.size()) + 2 * kGap + kRow;
            place(std::floor((screen - height) / 2), height);
            l.mine = l.privacy = {};
            for (size_t i = 0; i < l.choices.size(); ++i)
                l.choices[i] = {left, l.headingTop + kHeading + static_cast<float>(i) * kSharingPitch, width,
                                kRow};
            l.noticeTop = l.headingTop + kHeading + kSharingOptions.size() * kSharingPitch;
            l.close = {left, l.send.y, width, kRow};
            return l;
        }

        l.notice = Lines(i18n::TrOr("perlin.report.retention", "Deleted after 90 days."),
                         width - kSharingWidth - kGap);
        const float notice = kLine * static_cast<float>(std::max<size_t>(2, l.notice.size()));
        const float others = kHeading + 4 * kRow + 5 * kGap + notice;
        const float description =
            std::floor(std::clamp(screen - 2 * kMargin - others, kShortestDescription, kTallestDescription));
        const float height = others + description;
        const auto arrange = [&](float top) {
            place(top, height);
            l.bug = {left, top + kHeading, half, kRow};
            l.idea = {left + width - half, l.bug.y, half, kRow};
            l.title = {left, l.bug.y + kRow + kGap, width, kRow};
            l.description = {left, l.title.y + kRow + kGap, width, description};
            l.contact = {left, l.description.y + description + kGap, width, kRow};
            l.noticeTop = l.contact.y + kRow + kGap + 1;
            l.sharing = {left + width - kSharingWidth, l.noticeTop - 1, kSharingWidth, kRow};
        };
        const float top = std::floor((screen - height) / 2);
        arrange(top);
        if (raised != Field::None) {
            const Box& box = BoxOf(l, raised);
            const float covered = box.y + box.h - std::floor(screen * 0.45f);
            arrange(top - std::clamp(covered, 0.0f, std::max(0.0f, box.y - kMargin)));
        }
        return l;
    }

    std::string* Form::TextOf(Field field) {
        switch (field) {
        case Field::Title:
            return &draft.title;
        case Field::Description:
            return &draft.description;
        case Field::Contact:
            return &draft.contact;
        case Field::None:
            break;
        }
        return nullptr;
    }

    const std::string* Form::TextOf(Field field) const {
        return const_cast<Form*>(this)->TextOf(field);
    }

    void Form::Focus(Field field) {
        focus = field;
        editor.Reset();
        const std::string* text = TextOf(field);
        caret = text ? text->size() : 0;
        ShowCaret();
    }

    void Form::MoveFocus(int step) {
        const auto at = std::ranges::find(kFields, focus);
        const int count = static_cast<int>(kFields.size());
        const int index =
            at == kFields.end() ? (step > 0 ? -1 : count) : static_cast<int>(at - kFields.begin());
        Focus(kFields[static_cast<size_t>((index + step + count) % count)]);
    }

    void Form::MoveLine(int step) {
        const auto wrapped = Wrap(draft.description, textWidth);
        const size_t line = LineOf(wrapped, caret);
        const float x = OffsetX(wrapped, line, caret);
        if (step < 0 ? line == 0 : line + 1 == wrapped.lines.size())
            return;
        caret = CaretAt(wrapped, step < 0 ? line - 1 : line + 1, x);
    }

    bool Form::Type(const InputManager::Typed& typed) {
        if (sharingOpen) {
            if (!typed.character && typed.mouse < 0) {
                constexpr int count = static_cast<int>(kSharingOptions.size());
                if (typed.key == Key::Escape) {
                    sharingOpen = false;
                } else if (typed.key == Key::Tab || typed.key == Key::Up || typed.key == Key::Down) {
                    const int step = typed.shift || typed.key == Key::Up ? -1 : 1;
                    const int from = sharingFocus < 0 ? (step > 0 ? -1 : 0) : sharingFocus;
                    sharingFocus = (from + step + count) % count;
                } else if (typed.key == Key::Enter || typed.key == Key::Space) {
                    sharingChoice = sharingFocus;
                }
            }
            return true;
        }
        if (!typed.character && typed.mouse < 0 && typed.key == Key::Escape)
            return false;
        if (locked || typed.mouse >= 0)
            return true;
        if (!typed.character && typed.key == Key::Tab) {
            MoveFocus(typed.shift ? -1 : 1);
            return true;
        }
        std::string* text = TextOf(focus);
        if (!text)
            return true;
        const bool multiline = focus == Field::Description;
        if (!typed.character && typed.key == Key::Enter) {
            if (typed.ctrl) {
                submit = true;
                return true;
            }
            if (!multiline) {
                MoveFocus(1);
                return true;
            }
        }
        if (multiline && !typed.character && (typed.key == Key::Up || typed.key == Key::Down)) {
            MoveLine(typed.key == Key::Up ? -1 : 1);
            ShowCaret();
            return true;
        }

        const std::string before = *text;
        const size_t beforeCaret = caret;
        const size_t limit = LimitOf(focus);
        if (!typed.character && typed.key == Key::Enter) {
            size_t shown = 0, begin = 0, end = 0;
            editor.State(*text, shown, begin, end);
            if (shown != caret)
                begin = end = caret;
            editor.ReplaceRange(*text, caret, begin, end, "\n");
        } else {
            editor.Apply(typed, *text, caret,
                         {.maxBytes = limit * 4, .maxChars = limit, .multiline = multiline});
        }
        if (report::Length(*text) > limit) {
            *text = before;
            caret = beforeCaret;
            editor.Reset();
        }
        ShowCaret();
        return true;
    }

    size_t Form::FirstLine(size_t lines) const {
        return std::min(firstLine, lines - std::min(lines, shownLines));
    }

    void Form::ShowCaret() {
        if (focus != Field::Description || textWidth <= 0)
            return;
        const size_t line = LineOf(Wrap(draft.description, textWidth), caret);
        firstLine = std::clamp(firstLine, line + 1 - std::min(line + 1, shownLines), line);
    }

    void Form::PlaceCaret(Field field, const Box& box, float x, float y) {
        if (field != focus)
            Focus(field);
        const std::string& text = *TextOf(field);
        const bool multiline = field == Field::Description;
        const auto wrapped = Wrap(text, multiline ? textWidth : kUnlimited);
        const float shift = multiline ? 0 : ShiftX(wrapped, caret, box.w);
        const auto row = static_cast<size_t>(std::max(0.0f, (y - box.y - kPadding) / kLine));
        const size_t line = multiline ? row + FirstLine(wrapped.lines.size()) : 0;
        caret = CaretAt(wrapped, std::min(line, wrapped.lines.size() - 1), x - box.x - kPadding + shift);
        editor.Reset();
    }

    Target Form::Point(const Layout& layout, const Pointer& pointer) {
        const auto on = [&](const Box& box) {
            return box.Contains(pointer.x, pointer.y);
        };
        if (sharingOpen) {
            if (pointer.pressed) {
                if (on(layout.close))
                    sharingOpen = false;
                else
                    for (size_t i = 0; i < layout.choices.size(); ++i)
                        if (on(layout.choices[i]))
                            sharingChoice = static_cast<int>(i);
            }
            return Target::None;
        }
        textWidth = layout.description.w - 2 * kPadding - 2;
        shownLines = static_cast<size_t>(std::max(kLine, layout.description.h - 2 * kPadding) / kLine);
        if (pointer.wheel != 0 && on(layout.description)) {
            const size_t lines = Wrap(draft.description, textWidth).lines.size();
            const float last = static_cast<float>(lines - std::min(lines, shownLines));
            const float first = static_cast<float>(FirstLine(lines)) - pointer.wheel;
            firstLine = static_cast<size_t>(std::clamp(first, 0.0f, last));
        }
        if (!pointer.pressed)
            return Target::None;
        if (on(layout.close))
            return Target::Close;
        if (on(layout.send))
            return Target::Send;
        if (on(layout.mine))
            return Target::Mine;
        if (on(layout.privacy))
            return Target::Privacy;
        if (locked)
            return Target::None;
        if (on(layout.sharing)) {
            Focus(Field::None);
            sharingOpen = true;
            sharingFocus = -1;
            return Target::None;
        }
        constexpr std::array fields{Target::Title, Target::Description, Target::Contact};
        for (size_t i = 0; i < fields.size(); ++i)
            if (const Box& box = BoxOf(layout, kFields[i]); on(box)) {
                PlaceCaret(kFields[i], box, pointer.x, pointer.y);
                return fields[i];
            }
        Focus(Field::None);
        if (on(layout.bug)) {
            draft.kind = report::Kind::Bug;
            return Target::Bug;
        }
        if (on(layout.idea)) {
            draft.kind = report::Kind::Idea;
            return Target::Idea;
        }
        return Target::None;
    }

    void Form::Follow(const report::Status& status) {
        locked = status.state == report::State::Sending || status.state == report::State::Sent;
        if (status.state == report::State::Sent && report::Complete(draft)) {
            draft = {.contact = std::move(draft.contact)};
            Focus(Field::None);
        }
    }

    bool Form::TakeSubmit() {
        return std::exchange(submit, false);
    }

    bool Form::ApplySharingChoice(report::Sharing& saved, bool hasLog) {
        const int chosen = std::exchange(sharingChoice, -1);
        if (chosen < 0 || !SharingAvailable(static_cast<size_t>(chosen), saved, hasLog))
            return false;
        auto& enabled = saved.*kSharingOptions[static_cast<size_t>(chosen)].field;
        enabled = !enabled;
        return true;
    }

    void Form::DrawField(ui::SceneBuilder& scene, Field field, const Box& box, bool panel,
                         bool caretVisible) const {
        const bool focused = field == focus && !locked;
        const char* border = focused ? "#ffffff" : panel ? "#47494f" : "#a0a0a0";
        Frame(scene, box, border, panel ? "#0c0e11" : "#000000");
        const std::string& text = *TextOf(field);
        const bool multiline = field == Field::Description;
        const float inner = box.w - 2 * kPadding;
        const auto wrapped = Wrap(text, multiline ? inner - 2 : kUnlimited);
        const float shift = !multiline && focused ? ShiftX(wrapped, caret, box.w) : 0;
        const size_t first = multiline ? FirstLine(wrapped.lines.size()) : 0;
        const size_t end = multiline ? std::min(wrapped.lines.size(), first + shownLines) : 1;

        size_t shownCaret = 0, from = 0, to = 0;
        editor.State(text, shownCaret, from, to);
        if (!focused || shownCaret != caret)
            from = to = 0;
        const float top = multiline ? kPadding : 6;
        kit::Begin(scene, box.x + kPadding, box.y, inner, box.h, "clip");
        if (text.empty() && !focused)
            Text(scene, 0, static_cast<int>(top), static_cast<int>(inner), Placeholder(field, draft.kind),
                 "#8b8e96");
        for (size_t i = first; i < end; ++i) {
            const auto& line = wrapped.lines[i];
            const float y = top + static_cast<float>(i - first) * kLine;
            if (from < line.end && to > line.begin) {
                const float left = OffsetX(wrapped, i, std::max(from, line.begin));
                const float right = OffsetX(wrapped, i, std::min(to, line.end));
                kit::Rect(scene, left - shift, y - 1, right - left, kLine, "#3d6bffb4");
            }
            const std::string shownText = text.substr(line.begin, line.end - line.begin);
            const int room = static_cast<int>(std::ceil(Width(shownText))) + 1;
            if (room > 1)
                Text(scene, static_cast<int>(-shift), static_cast<int>(y), room, shownText,
                     locked ? "#a0a0a0" : "#ffffff");
            if (focused && caretVisible && LineOf(wrapped, caret) == i)
                kit::Rect(scene, OffsetX(wrapped, i, caret) - shift, y - 1, 1, kLine, "#ffffff");
        }
        scene.End();
    }

    ui::SceneDoc Form::Draw(const Layout& l, const report::Status& status, int guiW, int guiH, bool panel,
                            bool caretVisible, const report::Sharing& sharing) const {
        ui::SceneDoc doc;
        doc.scene.theme = ui::Theme::Options;
        ui::SceneBuilder scene(doc.scene.nodes);
        kit::Dim(scene, static_cast<float>(guiW), static_cast<float>(guiH), panel ? 122 : 128);
        if (panel)
            Frame(scene, l.frame, "#08090b", "#191b20ee");
        const bool showingSharing = l.choices.front().w > 0;
        kit::Heading(scene, static_cast<float>(guiW), l.headingTop,
                     showingSharing ? i18n::TrOr("perlin.report.share.title", "Report Data Sharing")
                                    : i18n::TrOr("perlin.report.title", "Report Issues"));
        const auto line = [&](float y, const std::string& text, const char* color, bool center = false) {
            const float width = l.frame.w - 2 * kMargin;
            const float space = center ? std::max(0.0f, std::floor((width - Width(text)) / 2)) : 0;
            Text(scene, static_cast<int>(l.frame.x + kMargin + space), static_cast<int>(y),
                 static_cast<int>(width - space), text, color);
        };

        if (showingSharing) {
            for (size_t i = 0; i < kSharingOptions.size(); ++i) {
                const auto& option = kSharingOptions[i];
                const bool on = sharing.*option.field;
                const std::string label =
                    i18n::TrOr(option.key, option.english) + "  " +
                    (on ? i18n::TrOr("options.on", "ON") : i18n::TrOr("options.off", "OFF"));
                const std::string id = "reportshare" + std::to_string(i);
                auto& node = Button(scene, id.c_str(), l.choices[i], label,
                                    !SharingAvailable(i, sharing, l.hasLog), on ? "#baff94" : "");
                if (sharingFocus == static_cast<int>(i))
                    node.cls += " latched";
            }
            for (size_t i = 0; i < l.notice.size(); ++i)
                line(l.noticeTop + static_cast<float>(i) * kLine, l.notice[i], "#a0a0a0");
            Button(scene, "reportsharingdone", l.close, i18n::TrOr("gui.done", "Done"), false);
            return doc;
        }
        if (l.mine.w > 0)
            Button(scene, "reportmine", l.mine, i18n::TrOr("perlin.report.mine", "My Reports"), false);
        Button(scene, "reportprivacy", l.privacy, i18n::TrOr("perlin.report.privacy", "Privacy"), false);

        if (status.state == report::State::Sent) {
            line(l.noticeTop, i18n::TrOr("perlin.report.sent", "Thank you. Your report has arrived."),
                 "#80ff20", true);
            line(l.noticeTop + kLine + 4,
                 i18n::TrOr("perlin.report.number", "Its number is") + " " + status.id, "#ffffff", true);
            line(l.noticeTop + 2 * (kLine + 4),
                 i18n::TrOr("perlin.report.later", "Perlin looks for our answer when it starts."), "#a0a0a0",
                 true);
            Button(scene, "reportagain", l.close, i18n::TrOr("perlin.report.again", "Write Another"), false);
            Button(scene, "reportdone", l.send, i18n::TrOr("gui.done", "Done"), false);
            return doc;
        }

        const auto choice = [&](const char* id, const Box& box, const std::string& label, bool chosen) {
            if (panel) {
                auto& node = Button(scene, id, box, label, locked);
                if (chosen)
                    node.cls += " latched";
                const int iconX = std::max(4, int((box.w - Width(label)) / 2) - 16);
                kit::Image(scene, box.x + iconX, box.y + 4, 12, 12,
                           std::string_view(id) == "reportbug" ? "mcres:ui/menus/bug.png"
                                                               : "mcres:ui/menus/idea.png",
                           "6");
                return;
            }
            Button(scene, id, box, label, locked, chosen ? "#baff94" : "");
            if (chosen && !locked)
                kit::Rect(scene, box.x + 2, box.y + 2, box.w - 4, 1, "#80c65a", "6");
        };
        const bool idea = draft.kind == report::Kind::Idea;
        choice("reportbug", l.bug, i18n::TrOr("perlin.report.bug", "Bug"), !idea);
        choice("reportidea", l.idea, i18n::TrOr("perlin.report.idea", "Idea"), idea);
        for (const Field field : kFields)
            DrawField(scene, field, BoxOf(l, field), panel, caretVisible);

        const bool failed = status.state == report::State::Failed;
        std::vector<std::string> lines = l.notice;
        if (failed) {
            const report::FailureText why = report::TextOf(status.failure);
            lines = Lines(i18n::TrOr(why.key, why.english), l.title.w - kSharingWidth - kGap);
        }
        Button(scene, "reportsharing", l.sharing, i18n::TrOr("perlin.report.share.button", "Data Sharing"),
               locked);
        for (size_t i = 0; i < lines.size(); ++i)
            line(l.noticeTop + static_cast<float>(i) * kLine, lines[i], failed ? "#ff5555" : "#a0a0a0");
        Button(scene, "reportcancel", l.close, i18n::TrOr("gui.cancel", "Cancel"), false);
        Button(scene, "reportsend", l.send,
               locked ? i18n::TrOr("perlin.report.sending", "Sending...")
                      : i18n::TrOr("perlin.report.send", "Send"),
               locked || !report::Complete(draft));
        return doc;
    }
}
