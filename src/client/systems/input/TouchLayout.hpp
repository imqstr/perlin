#pragma once

#include <algorithm>
#include <cmath>

namespace perlin::touchlayout {
    enum class EditorTool { None = -1, Shrink, Enlarge, ToggleVisibility, Reset, Done, Count };

    struct ToolBox {
        float x, y, w, h;
        const char* label;
    };

    constexpr int kToolCount = static_cast<int>(EditorTool::Count);
    constexpr float kToolHeight = 20.0f;

    inline void ToolBoxes(int width, int height, ToolBox out[kToolCount], bool hiddenSelected = false) {
        const float shortAxis = static_cast<float>(std::min(width, height));
        const float scale = std::max(1.0f, std::round(0.075f * shortAxis / kToolHeight));
        const float buttonHeight = kToolHeight * scale;
        const float gap = 4.0f * scale;
        const float labelWidth = 48.0f * scale;
        const float widths[kToolCount] = {buttonHeight, buttonHeight, labelWidth, labelWidth, labelWidth};
        float totalWidth = (kToolCount - 1) * gap;
        for (float buttonWidth : widths)
            totalWidth += buttonWidth;
        float x = std::round(static_cast<float>(width) * 0.5f - totalWidth * 0.5f);
        const float y = std::round(static_cast<float>(height) * 0.5f - buttonHeight * 0.5f);
        const char* labels[kToolCount] = {"-", "+", hiddenSelected ? "Show" : "Hide", "Reset", "Done"};
        for (int i = 0; i < kToolCount; i++) {
            out[i] = {x, y, widths[i], buttonHeight, labels[i]};
            x += widths[i] + gap;
        }
    }
}
