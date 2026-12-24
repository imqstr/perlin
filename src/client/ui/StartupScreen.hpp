#pragma once
#include "client/systems/text/BuiltinGlyphs.hpp"
#include "client/ui/GuiScale.hpp"
#include <string_view>
#include <algorithm>

namespace perlin::ui {
    enum class StartupStage {
        Window, Storage, Configuration, Samples, Mods, Accounts, SignIn, Context,
        Workers, Services, Screens, Graphics, Level, Hand, Entities, Ready
    };

    struct StartupRect {
        int x, y, w, h;
    };

    // Each event marks completed work. Show the operation about to run, even before fonts load.
    inline constexpr std::string_view kStartupTasks[] = {
        "Preparing storage...", "Loading configuration...", "Checking resources...", "Loading mods...",
        "Loading accounts...", "Preparing sign-in...", "Creating graphics context...", "Starting workers...",
        "Starting services...", "Preparing menus...", "Initializing graphics...", "Preparing world renderer...",
        "Preparing hand renderer...", "Preparing entities...", "Finishing startup...", "Done"
    };
    static_assert(sizeof(kStartupTasks) / sizeof(*kStartupTasks) == int(StartupStage::Ready) + 1);

    // The software window and GPU use the same geometry. Colors are opaque 0xRRGGBB.
    template<class Draw> void StartupScreen(int w, int h, StartupStage stage, Draw draw) {
        if (w <= 0 || h <= 0)
            return;
        draw(StartupRect{0, 0, w, h}, 0x1d2230u, 0x101116u);
        const int scale = JavaGuiScale(w, h, 0);
        const int width = std::min(240, w / scale - 40);
        if (width < 8 || h < 20)
            return;
        const int left = (w - width * scale) / 2;
        const int top = (h - 112 * scale) / 2;
        const auto solid = [&](int x, int y, int bw, int bh, uint32_t color) {
            if (bw > 0)
                draw(StartupRect{left + x * scale, top + y * scale, bw * scale, bh * scale}, color, color);
        };
        // Trim empty columns exactly as McFont::UseBuiltin does.
        const auto glyphs = [](std::string_view str, auto emit) {
            int pen = 0;
            for (char ch : str) {
                const auto& bits = kFont5x7[ch - ' '];
                int first = 0, end = 5;
                while (first < end && !bits[first])
                    ++first;
                while (end > first && !bits[end - 1])
                    --end;
                for (int col = first; col < end; ++col)
                    emit(pen + col - first, bits[col]);
                pen += ch == ' ' ? 4 : end - first + 1;
            }
            return pen;
        };
        enum class Align { Left, Center, Right };
        const auto text = [&](std::string_view str, int y, Align align, uint32_t rgb) {
            const int size = glyphs(str, [](int, uint8_t) {});
            const int x = align == Align::Center ? (width - size) / 2 : align == Align::Right ? width - size : 0;
            if (left + x * scale < 0 || left + (x + size) * scale > w)
                return;
            for (int shadow : {1, 0}) {
                const auto color = shadow ? (rgb >> 2) & 0x3f3f3fu : rgb;
                glyphs(str, [&](int col, uint8_t bits) {
                    for (int row = 0; row < 8;) {
                        if (!(bits & (1 << row))) {
                            ++row;
                            continue;
                        }
                        const int start = row++;
                        while (row < 8 && (bits & (1 << row)))
                            ++row;
                        solid(x + col + shadow, y + start + shadow, 1, row - start, color);
                    }
                });
            }
        };
        const int step = int(stage);
        constexpr int split = int(StartupStage::Screens), count = int(StartupStage::Ready);
        const auto bar = [&](int y, int done, int total) {
            solid(0, y, width, 5, 0x05060a);
            solid(1, y + 1, (width - 2) * done / total, 3, 0x62d26a);
        };
        if (h < 112 || width < 170) {
            text(kStartupTasks[step], 47, Align::Center, 0xffffff);
            bar(59, step, count);
            return;
        }
        text("Launching Perlin", 0, Align::Center, 0xffffff);
        text(step == count ? "Ready" : "Preparing the game", 12, Align::Center, 0x9a9ca6);
        const auto row = [&](int y, std::string_view label, int begin, int end) {
            text(label, y, Align::Left, 0xffffff);
            bar(y + 12, std::clamp(step, begin, end) - begin, end - begin);
            text(step < begin ? "Waiting..." : step >= end ? "Done" : kStartupTasks[step],
                 y + 20, Align::Right, 0x9a9ca6);
        };
        row(30, "Resources and services", 0, split);
        row(72, "Graphics and world", split, count);
    }
}
