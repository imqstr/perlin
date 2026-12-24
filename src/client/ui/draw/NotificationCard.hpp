#pragma once
#include "client/systems/hud/ButtonPalette.hpp"
#include "client/ui/Notifications.hpp"
#include "client/ui/draw/Canvas.hpp"
#include "client/systems/text/WrapFormattedText.hpp"
#include <cmath>

namespace perlin::ui::draw {
    struct CardSize {
        int width, height;
        bool dismissible = false;
        Notifications::Target DismissTarget(uint64_t serial, float x, float y, float scale) const {
            if (!dismissible)
                return {};
            return {serial, x + 7 * scale, y + (height - 23) * scale, (width - 14) * scale, 16 * scale};
        }
    };

    // The card has its own retained batches. The last batch is the timer,
    // scaled from its left edge without rebuilding the glyphs or the HUD.
    inline CardSize BuildNotification(Canvas& c, const Notification& item, int availableW, int availableH,
                                      bool menuCard, const McFont& font) {
        c.SetLayer(UiLayer::Top);
        const int width = std::min(204, availableW);
        const int inset = width >= 132 ? 32 : 8;
        const int content = width - inset - 8;
        const bool warning = item.kind == NoticeKind::Warning;
        const auto accent = Rgb(warning                           ? 0xffce55
                                : item.kind == NoticeKind::Social ? 0xa9baff
                                : item.kind == NoticeKind::Plugin ? 0x79d9f7
                                                                  : 0x92df68);
        const auto fit = [&](std::string text, bool bold, bool more) {
            if (!more && font.Width(text, 1.f, bold) <= content)
                return text;
            size_t i = 0, end = 0;
            uint32_t cp;
            float used = font.Width("...", 1.f, bold);
            while (McFont::Next(text, i, cp)) {
                used += font.Advance(cp) + (bold ? 1 : 0);
                if (used > content)
                    break;
                end = i;
            }
            return text.substr(0, end) + "...";
        };
        std::string title = StripFormatCodes(item.title);
        std::replace(title.begin(), title.end(), '\n', ' ');
        title = fit(title.empty() ? "Perlin" : title, true, false);
        const bool dismissible = menuCard && availableH >= 61;
        const int footer = dismissible ? 19 : 0;
        const int limit = std::clamp((availableH - 29 - footer) / 10, 1, 6);
        std::vector<std::string> lines;
        const std::string body = StripFormatCodes(item.body.substr(0, 2048));
        for (size_t at = 0; at < body.size() && static_cast<int>(lines.size()) <= limit;) {
            const auto next = body.find('\n', at);
            for (auto& row : WrapFormattedText(font, body.substr(at, next - at), content)) {
                lines.push_back(std::move(row));
                if (static_cast<int>(lines.size()) > limit)
                    break;
            }
            if (next == std::string::npos)
                break;
            at = next + 1;
        }
        const int count = std::min(limit, static_cast<int>(lines.size()));
        const int height = std::min(availableH, std::max(42, 29 + 10 * count) + footer);
        const float w = static_cast<float>(width), h = static_cast<float>(height);
        c.Solid(0, 0, w, h, Rgb(button::shadow));
        const auto rim = Rgb(button::rim, 170);
        c.Solid(0, 0, w, 1, rim);
        c.Solid(0, 1, 1, h - 2, rim);
        c.Solid(w - 1, 1, 1, h - 2, rim);
        c.Solid(0, h - 1, w, 1, Rgb(button::border));
        if (inset == 32) {
            // A recessed stone tile with a pixel bell or a warning triangle.
            c.Solid(7, 8, 19, 19, Rgb(button::rim));
            c.Solid(7, 8, 19, 18, Rgb(button::border));
            c.Solid(8, 9, 17, 16, Rgb(button::shadow));
            if (warning) {
                for (int i = 0; i < 6; ++i)
                    c.Solid(16 - i, 11 + i * 2, 1 + i * 2, 2, accent);
                c.Solid(16, 15, 1, 4, Rgb(0x34240a));
                c.Solid(16, 20, 1, 1, Rgb(0x34240a));
            } else {
                c.Solid(15, 11, 3, 2, accent);
                c.Solid(13, 13, 7, 2, accent);
                c.Solid(12, 15, 9, 4, accent);
                c.Solid(11, 19, 11, 2, accent);
                c.Solid(15, 22, 3, 1, accent);
                c.Solid(13, 15, 1, 3, Rgb(0xffffff));
            }
        }
        Face face;
        face.shadow = true;
        face.bold = true;
        c.Text(face, title, inset, 15, accent);
        face.bold = false;
        for (int i = 0; i < count; ++i) {
            const bool more =
                i + 1 == count && (static_cast<int>(lines.size()) > count || item.body.size() > 2048);
            c.Text(face, fit(lines[i], false, more), inset, 28 + 10 * i, Rgb(0xf0f1f3));
        }
        const CardSize size{width, height, dismissible};
        if (dismissible) {
            const auto button = size.DismissTarget(item.serial, 0, 0, 1);
            c.Solid(button.x, button.y, button.w, button.h, Rgb(0, 155));
            c.Text(face, "Dismiss", std::floor((w - font.Width("Dismiss")) / 2), button.y + 11,
                   Rgb(0xffffff));
            // A separate retained batch toggles on hover without rebuilding the text.
            c.SetShift(1);
            const auto white = Rgb(0xffffff);
            c.Solid(button.x, button.y, button.w, 1, white);
            c.Solid(button.x, button.y + button.h - 1, button.w, 1, white);
            c.Solid(button.x, button.y + 1, 1, button.h - 2, white);
            c.Solid(button.x + button.w - 1, button.y + 1, 1, button.h - 2, white);
        }
        c.SetShift(0);
        const float bar = 3.f / c.Device();
        c.Solid(0, h - 1 - bar, w - 4, bar, accent);
        return size;
    }
}
