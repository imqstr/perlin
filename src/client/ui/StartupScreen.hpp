#pragma once
#include <algorithm>
#include <cmath>
#include <chrono>

namespace perlin::ui {
    enum class StartupStage {
        Window, Storage, Configuration, Samples, Mods, Accounts, SignIn, Context,
        Workers, Services, Screens, Graphics, Level, Hand, Entities, Ready
    };

    // The main thread hands this state to the render thread at launch.
    // Cap frame time so blocking initialization cannot skip the animation.
    class StartupMeter {
        using Clock = std::chrono::steady_clock;
        Clock::time_point previous{};
        double shown = 0;
        bool started = false;

    public:
        int Sample(StartupStage stage, Clock::time_point now = Clock::now()) {
            const double target = 100.0 * int(stage) / int(StartupStage::Ready);
            const double dt = started ? std::clamp(std::chrono::duration<double>(now - previous).count(),
                                                   0.0, 0.032) : 0.0;
            started = true;
            previous = now;
            const double delta = std::max(0.0, target - shown);
            const double speed = std::min(360.0, 70.0 + 20.0 * shown);
            shown += std::min(speed * dt, delta * (1.0 - std::exp(-22.0 * dt)));
            if (delta < 0.25 && target >= shown)
                shown = target;
            return static_cast<int>(shown);
        }
    };

    struct StartupRect {
        int x, y, w, h;
    };

    // Both the native window and the GPU use the same pixel layout.
    template<class Draw> void StartupScreen(int w, int h, int percent, Draw draw) {
        if (w < 32 || h < 32)
            return;
        const int side = std::min(w, h);
        const int size = std::max(8, side / 6);
        const int line = std::clamp(side / 360, 1, 4);
        const int width = std::min(w * 3 / 5, side * 4 / 5);
        const int height = std::max(6 * line, side / 48);
        // Center the whole stack, including the fixed-height percentage row.
        const int px = std::max(1, side / 220);
        const int gap = std::max(1, side / 15);
        const int logoY = (h - size - gap - height - 13 * px) / 2;
        const int x = (w - width) / 2;
        const int y = logoY + size + gap;
        percent = std::clamp(percent, 0, 100);
        const int fill = static_cast<int>(std::lround((width - 4 * line) * (percent / 100.f)));
        draw(StartupRect{0, 0, w, h}, false, false);
        draw(StartupRect{(w - size) / 2, logoY, size, size}, false, true);
        draw(StartupRect{x, y, width, height}, true, false);
        draw(StartupRect{x + line, y + line, width - 2 * line, height - 2 * line}, false, false);
        if (fill)
            draw(StartupRect{x + 2 * line, y + 2 * line, fill, height - 4 * line}, true, false);

        // The native splash precedes font loading. Each row uses five bits.
        static constexpr unsigned char glyphs[][7] = {
            {14,17,19,21,25,17,14}, {4,12,4,4,4,4,31}, {14,17,1,2,4,8,31},
            {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,30,1,1,17,14},
            {6,8,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
            {14,17,17,15,1,2,12}, {17,18,2,4,8,9,17}
        };
        const int digits[] = {percent / 100, percent / 10 % 10, percent % 10, 10};
        const int first = percent == 100 ? 0 : percent >= 10 ? 1 : 2;
        const int top = y + height + 6 * px;
        if (top + 7 * px > h)
            return;
        int left = (w - ((4 - first) * 6 - 1) * px) / 2;
        for (int i = first; i < 4; ++i, left += 6 * px) {
            for (int row = 0; row < 7; ++row) {
                const int bits = glyphs[digits[i]][row];
                for (int col = 0; col < 5;) {
                    if (!(bits & (16 >> col))) {
                        ++col;
                        continue;
                    }
                    const int start = col++;
                    while (col < 5 && (bits & (16 >> col)))
                        ++col;
                    draw(StartupRect{left + start * px, top + row * px, (col - start) * px, px}, true, false);
                }
            }
        }
    }
}
