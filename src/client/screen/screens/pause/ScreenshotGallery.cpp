#include "ScreenshotGallery.hpp"
#include "client/ui/PanelText.hpp"
#include <algorithm>
#include <cmath>

namespace perlin::screen::screenshots {
    namespace kit = ui::kit;
    static void Text(ui::SceneBuilder& b, int x, int y, int width, const std::string& text,
                     const char* color = "#ffffff", bool heading = false, bool right = false) {
        ui::panel_text::Text(b, x, y, width, text, color, heading, right);
        b.Current().back().z = "7";
    }

    ui::SceneDoc Gallery::Draw(int w, int h, int mx, int my, bool pressed, bool down, float wheel) {
        ui::SceneDoc doc;
        doc.scene.theme = ui::Theme::Options;
        ui::SceneBuilder b(doc.scene.nodes);
        const int edge = w >= 550 ? 12 : 5;
        const int right = w - edge, top = edge + 25, footer = h - edge - 20, bottom = footer - 5;
        const int split = edge + std::clamp(w / 4, std::min(112, w / 3), 160);
        const int done = std::clamp(w / 6, 53, 112);
        const auto inside = [&](int x, int y, int width, int height) {
            return mx >= x && my >= y && mx < x + width && my < y + height;
        };
        hit.clear();
        hitIndex = -1;
        visible.clear();
        kit::Dim(b, static_cast<float>(w), static_cast<float>(h), 122);
        const auto panel = [&](int x, int width, const char* color) {
            kit::Rect(b, x, top, width, bottom - top, "#08090b", "0");
            kit::Rect(b, x + 1, top + 1, width - 2, bottom - top - 2, color, "1");
        };
        const auto control = [&](const char* id, int x, int y, int width, const std::string& text,
                                 const char* icon, bool selected = false) {
            auto& btn = kit::Button(b, id, x, y, width, kit::Plain(""));
            if (selected)
                btn.cls += " latched";
            kit::Image(b, x + (text.empty() ? 4 : 3), y + 4, 12, 12, icon, "6");
            if (!text.empty())
                Text(b, x + 18, y + 6, width - 21, text);
            if (inside(x, y, width, 20))
                hit = id;
        };
        const auto picture = [&](int index, int x, int y, int width, int height) {
            visible.insert(index);
            const auto found = ready.find(index);
            if (found == ready.end() || found->second.full != (preview >= 0) ||
                found->second.source.empty()) {
                const bool bad = found != ready.end() && !found->second.width;
                Text(b, x + 4, y + height / 2 - 4, width - 8, bad ? "Unreadable image" : "Loading...",
                     "#bbc0ca");
                return;
            }
            const auto& pic = found->second;
            const double scale = std::min(double(width) / pic.width, double(height) / pic.height);
            const int pw = std::max(1, int(pic.width * scale)), ph = std::max(1, int(pic.height * scale));
            kit::Image(b, x + (width - pw) / 2, y + (height - ph) / 2, pw, ph, pic.source, "3");
        };
        const char* star = "mcres:ui/wardrobe/favorites.png";
        const char* emptyStar = "mcres:ui/menus/star.png";
        if (preview >= 0) {
            const int index = filtered[preview];
            const auto& shot = shots[index];
            Text(b, edge, edge + 6, w - 2 * edge - done - 5, shot.name);
            control("back", right - done, edge, done, "Back", "mcres:ui/menus/back.png");
            panel(edge, right - edge, "#101115");
            picture(index, edge + 29, top + 5, w - 2 * edge - 58, bottom - top - 10);
            const int mid = (top + bottom) / 2 - 10;
            control("prev", edge + 4, mid, 20, "", "mcres:ui/menus/back.png");
            control("next", right - 24, mid, 20, "", "mcres:ui/menus/next.png");
            const bool liked = favorites.contains(shot.name);
            control("star", right - 166, footer, 81, liked ? "Unfavorite" : "Favorite",
                    liked ? star : emptyStar);
            control("download", right - 81, footer, 81, "Download", "mcres:ui/menus/download.png");
            std::string meta = shot.day;
            if (auto it = ready.find(index); it != ready.end() && it->second.width)
                meta += "  " + std::to_string(it->second.width) + " x " + std::to_string(it->second.height);
            Text(b, edge, footer + 6, w - 2 * edge - 170, message.empty() ? meta : message);
            return doc;
        }

        kit::Rect(b, edge, edge, right - edge, 20, focus ? "#ffffff" : "#47494f");
        kit::Rect(b, edge + 1, edge + 1, right - edge - 2, 18, "#0c0e11");
        kit::Image(b, edge + 5, edge + 4, 12, 12, "mcres:ui/menus/search.png", "3");
        Text(b, edge + 21, edge + 6, right - edge - 76,
             search.empty() && !focus ? "Search screenshots..." : search + (focus ? "_" : ""),
             focus ? "#ffffff" : "#c0c2c6");
        Text(b, right - 50, edge + 6, 44, search.empty() ? "Ctrl + F" : "Clear", "#b5b9c1", false, true);
        if (inside(edge, edge, right - edge, 20))
            hit = mx >= right - 50 && !search.empty() ? "clear" : "search";
        panel(edge, split - edge - 4, "#121418");
        panel(split, right - split, "#191b20");
        const int left = edge + 5, width = split - left - 9;
        kit::Image(b, left, top + 5, 12, 12, "mcres:ui/menus/camera.png", "3");
        Text(b, left + 16, top + 7, width - 16, "Screenshots");
        control("all", left, top + 22, width, "All", "mcres:ui/menus/all.png", !onlyFavorites);
        control("favorites", left, top + 46, width, "Favorites", star, onlyFavorites);
        control("sort", left, top + 70, width, oldest ? "Oldest first" : "Newest first",
                "mcres:ui/menus/sort.png");
        control("folder", left, bottom - 49, width, "Open Folder", "mcres:ui/settings/resource_packs.png");
        control("import", left, bottom - 25, width, "Choose Images", "mcres:ui/menus/images.png");
        control("done", right - done, footer, done, "Done", "mcres:ui/menus/done.png");
        Text(b, edge, footer + 6, right - edge - done - 4,
             message.empty()
                 ? std::to_string(filtered.size()) + " / " + std::to_string(shots.size()) + " screenshots"
                 : message);
        if (filtered.empty()) {
            Text(b, split + 7, top + 9, right - split - 14,
                 shots.empty() ? "No screenshots yet" : "No matching screenshots");
            return doc;
        }

        const int area = right - split - 19;
        const int cols = std::clamp((area + 6) / (w < 370 ? 78 : 110), 1, 24);
        const int tile = (area + 6) / cols - 6;
        const int imageH = std::clamp(tile * 9 / 16, 24, std::max(24, bottom - top - 38));
        const int pitch = imageH + 32;
        const int lines = std::clamp((bottom - top - 6) / pitch, 1, 48 / cols);
        std::vector<int> starts;
        for (int i = 0; i < static_cast<int>(filtered.size()); ++i) {
            if (!i || i - starts.back() >= cols || shots[filtered[i]].day != shots[filtered[i - 1]].day)
                starts.push_back(i);
        }
        const int count = static_cast<int>(starts.size());
        const int last = std::max(0, count - lines);
        row = std::clamp(row - (wheel > 0 ? 1 : wheel < 0 ? -1 : 0), 0, last);
        auto bar = ui::MakeScrollbar(right - 8, top + 3, bottom - top - 6, count * pitch, row, last);
        const bool dragging = drag.Update(bar, mx, my, pressed, down, row);
        if (last) {
            bar = ui::MakeScrollbar(right - 8, top + 3, bottom - top - 6, count * pitch, row, last);
            kit::Rect(b, bar.x, bar.thumbY, 5, bar.thumbH, "#858a92", "4");
        }
        for (int r = row; r < std::min(count, row + lines); ++r) {
            const int y = top + 5 + (r - row) * pitch;
            const int first = starts[r], end = r + 1 < count ? starts[r + 1] : int(filtered.size());
            const auto& date = shots[filtered[first]].day;
            if (r == row || date != shots[filtered[first - 1]].day)
                Text(b, split + 6, y, area, date);
            else
                kit::Rect(b, split + 6, y + 4, area, 1, "#34363c", "2");
            for (int pos = first; pos < end; ++pos) {
                const int index = filtered[pos], x = split + 6 + (pos - first) * (tile + 6);
                const auto& shot = shots[index];
                const int iy = y + 12;
                const bool hot = inside(x, iy, tile, imageH + 12);
                kit::Rect(b, x, iy, tile, imageH, hot ? "#ffffff" : "#505359", "2");
                kit::Rect(b, x + 1, iy + 1, tile - 2, imageH - 2, "#0c0e11", "2");
                picture(index, x + 1, iy + 1, tile - 2, imageH - 2);
                Text(b, x, iy + imageH + 3, tile, shot.name, "#d0d4db");
                kit::Image(b, x + tile - 15, iy + 3, 12, 12, favorites.contains(shot.name) ? star : emptyStar,
                           "4");
                if (hot && !dragging) {
                    hit = inside(x + tile - 18, iy, 18, 18) ? "star" : "open";
                    hitIndex = pos;
                }
            }
        }
        if (dragging)
            hit.clear();
        return doc;
    }
}
