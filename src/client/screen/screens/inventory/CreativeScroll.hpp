#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>

namespace perlin::screen::creative_scroll {
    inline constexpr int kColumns = 9;
    inline constexpr int kVisibleRows = 5;
    inline constexpr int kVisibleCells = kColumns * kVisibleRows;

    inline constexpr int kTrackLeft = 174;
    inline constexpr int kTrackTop = 18;
    inline constexpr int kTrackHeight = 112;
    inline constexpr int kThumbHeight = 15;
    inline constexpr float kThumbCenter = kThumbHeight / 2.0f;
    inline constexpr float kTravel = kTrackHeight - kThumbHeight;

    constexpr int RowCount(std::size_t cells) {
        return static_cast<int>((cells + (kColumns - 1)) / kColumns);
    }

    constexpr bool HitTrack(float x, float y, int panelX, int panelY) {
        // The 14-pixel artwork accepts clicks two pixels beyond its right edge.
        constexpr int hitWidth = 16;
        return x >= panelX + kTrackLeft && x < panelX + (kTrackLeft + hitWidth) && y >= panelY + kTrackTop &&
               y < panelY + (kTrackTop + kTrackHeight);
    }

    inline float Wheel(float current, float delta, int totalRows, int visibleRows = kVisibleRows) {
        const int maxRow = std::max(0, totalRows - visibleRows);
        if (maxRow == 0)
            return 0.0f;
        if (!std::isfinite(delta))
            return std::clamp(current, 0.0f, 1.0f);
        // One wheel notch moves one complete row. Preserve fractional wheel deltas.
        return std::clamp(current - delta / static_cast<float>(maxRow), 0.0f, 1.0f);
    }
    inline float Track(float cursorY, float trackTop, float travel) {
        return travel > 0.0f ? std::clamp((cursorY - trackTop) / travel, 0.0f, 1.0f) : 0.0f;
    }
    inline int FirstRow(float scroll, int totalRows, int visibleRows = kVisibleRows) {
        return static_cast<int>(std::lround(std::clamp(scroll, 0.0f, 1.0f) *
                                            static_cast<float>(std::max(0, totalRows - visibleRows))));
    }
}
