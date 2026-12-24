#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace perlin {
    inline constexpr uint32_t kWorldIconWidth = 384, kWorldIconHeight = 216;

    // The middle of the picture in 16:9, as the mean of the pixels that each pixel of the icon covers.
    inline std::vector<uint8_t> WorldIconPixels(const uint8_t* bgra, uint32_t w, uint32_t h, uint32_t pitch) {
        uint32_t cw = w, ch = w * 9 / 16;
        if (ch > h) {
            ch = h;
            cw = h * 16 / 9;
        }
        const uint32_t x0 = (w - cw) / 2, y0 = (h - ch) / 2;
        std::vector<uint8_t> rgb(static_cast<size_t>(kWorldIconWidth) * kWorldIconHeight * 3);
        std::vector<uint32_t> rows(static_cast<size_t>(cw) * 4);
        uint8_t* out = rgb.data();
        for (uint32_t y = 0; y < kWorldIconHeight; y++) {
            const uint32_t top = y0 + y * ch / kWorldIconHeight;
            const uint32_t bottom = std::min(h, std::max(top + 1, y0 + (y + 1) * ch / kWorldIconHeight));
            std::ranges::fill(rows, 0u);
            for (uint32_t sy = top; sy < bottom; sy++) {
                const uint8_t* line = bgra + static_cast<size_t>(sy) * pitch + static_cast<size_t>(x0) * 4;
                for (size_t i = 0; i < rows.size(); i++)
                    rows[i] += line[i];
            }
            for (uint32_t x = 0; x < kWorldIconWidth; x++) {
                const uint32_t left = x * cw / kWorldIconWidth;
                const uint32_t right = std::max(left + 1, (x + 1) * cw / kWorldIconWidth);
                uint32_t sum[3] = {};
                for (uint32_t sx = left; sx < right; sx++)
                    for (int c = 0; c < 3; c++)
                        sum[c] += rows[static_cast<size_t>(sx) * 4 + 2 - c];
                const uint32_t n = (bottom - top) * (right - left);
                for (const uint32_t total : sum)
                    *out++ = static_cast<uint8_t>(total / n);
            }
        }
        return rgb;
    }

    class WorldIconCapture {
        using Clock = std::chrono::steady_clock;
        enum class Stage { Idle, WaitingForWorld, DrainingFrames, RestoreHud };

    public:
        void Start(bool& showHud) {
            Cancel(showHud);
            stage = Stage::WaitingForWorld;
        }

        void Cancel(bool& showHud) {
            if (stage == Stage::DrainingFrames || stage == Stage::RestoreHud)
                showHud = savedHud;
            readyAt.reset();
            stage = Stage::Idle;
        }

        [[nodiscard]] bool Active() const {
            return stage != Stage::Idle;
        }

        [[nodiscard]] bool Advance(Clock::time_point now, bool ready, bool obstructed, bool& showHud) {
            switch (stage) {
            case Stage::Idle:
                return false;
            case Stage::WaitingForWorld:
                if (!ready)
                    readyAt.reset();
                else if (!obstructed) {
                    if (!readyAt)
                        readyAt = now + std::chrono::seconds(4);
                    if (now >= *readyAt) {
                        savedHud = showHud;
                        showHud = false;
                        // Drain two frames built before the HUD was hidden.
                        framesToDrain = 2;
                        stage = Stage::DrainingFrames;
                    }
                }
                return false;
            case Stage::DrainingFrames:
                if (framesToDrain > 0) {
                    --framesToDrain;
                    return false;
                }
                stage = Stage::RestoreHud;
                return true;
            case Stage::RestoreHud:
                Cancel(showHud);
                return false;
            }
            return false;
        }

    private:
        Stage stage = Stage::Idle;
        bool savedHud = true;
        int framesToDrain = 0;
        std::optional<Clock::time_point> readyAt;
    };
}
