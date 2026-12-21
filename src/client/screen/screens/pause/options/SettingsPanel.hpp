#pragma once
#include <algorithm>
#include <array>
#include <bitset>
#include <cctype>
#include <cmath>
#include <chrono>
#include <unordered_map>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::screen::settings {
    enum class Page {
        Video, Quality, Performance, Animations, Particles, Shaders, Hud, Chat, Language, Accessibility,
        Mouse, Bindings, Controller, Touch, Audio, Appearance, World, Resources, Perlin, Storage, Count
    };
    constexpr int count = static_cast<int>(Page::Count);
    struct Category { const char* group; const char* name; };
    inline constexpr Category categories[] = {
        {"Graphics","Video Settings"}, {"","Quality"}, {"","Performance"}, {"","Animations"},
        {"","Particles"}, {"","Shader Packs"}, {"Interface","HUD"}, {"","Chat"}, {"","Language"},
        {"","Accessibility"}, {"Controls","Keyboard & Mouse"}, {"","Key Bindings"}, {"","Controller"},
        {"","Touch"}, {"Game","Audio"}, {"","Appearance"}, {"","World"}, {"","Resource Packs"},
        {"","Perlin"}, {"","Storage"}
    };
    static_assert(std::size(categories) == count);
    inline std::string Fold(std::string_view text) {
        std::string result;
        for (unsigned char c : text) {
            if (c >= 128 || std::isalnum(c))
                result += static_cast<char>(std::tolower(c));
            else if (!result.empty() && result.back() != ' ')
                result += ' ';
        }
        return result;
    }
    inline bool Matches(std::string_view query, const std::string& haystack) {
        if (query.empty())
            return true;
        const auto text = Fold(haystack);
        while (!query.empty()) {
            const auto end = query.find(' ');
            if (text.find(query.substr(0, end)) == std::string::npos)
                return false;
            if (end == std::string::npos)
                break;
            query.remove_prefix(end + 1);
        }
        return true;
    }
    struct State {
        Page page = Page::Video;
        std::string search;
        std::unordered_map<std::string, std::string> descriptions;
        std::string language;
        // Cache only presentation data. Row callbacks belong to the current pause frame.
        std::chrono::steady_clock::time_point refresh{};
        float lastX = -1, lastY = -1, dragX = -1;
        int lastWidth = 0, lastHeight = 0;
        bool focused = false;
        float sideScroll = 0, grab = 0;
        int scrolling = 0, keyTarget = -1;
        std::bitset<count> changed;
    };
    struct Layout {
        int margin, left, split, right, top, bottom, footer, control, slider, button;
        std::array<int, count> nav{};
        int sideHeight = 0;
        std::vector<int> row;
        int height = 0;
        Layout(int w, int h) {
            margin = w >= 550 ? 12 : 5;
            left = margin;
            right = w - margin;
            split = left + std::clamp(w / 4, std::min(89, w / 3), 160);
            top = margin + 25;
            footer = h - margin - 20;
            bottom = footer - 5;
            const int space = right - split - 22;
            control = std::max(50, std::min(space / 2, std::max(92, space * 39 / 100)));
            slider = std::max(24, control - std::clamp(control / 3, 46, 78));
            button = std::clamp(w / 6, 53, 112);
            for (int i = 0; i < count; ++i) {
                if (*categories[i].group)
                    sideHeight += 19;
                nav[i] = sideHeight;
                sideHeight += 19;
            }
        }
        int viewport() const { return bottom - top - 4; }
        void Add(bool header, bool description) {
            row.push_back(height);
            height += header ? 20 : description ? 34 : 26;
        }
    };
}
