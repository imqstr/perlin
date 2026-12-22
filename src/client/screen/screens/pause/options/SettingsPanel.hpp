#pragma once
#include "client/systems/resources/PackPriority.hpp"
#include "client/systems/resources/ShaderPack.hpp"
#include <memory>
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

namespace perlin::jshader {
    class ShaderPackInstance;
}

namespace perlin::screen::settings {
    enum class Page {
        Video,
        Quality,
        Animations,
        Particles,
        Hud,
        Chat,
        Language,
        Mouse,
        Controller,
        Touch,
        Audio,
        Appearance,
        World,
        Resources,
        Shaders,
        Storage,
        Perlin,
        Count
    };
    constexpr int count = static_cast<int>(Page::Count);
    struct Category {
        const char* group;
        const char* name;
    };
    inline constexpr Category categories[] = {{"Graphics", "Video Settings"},
                                              {"", "Quality"},
                                              {"", "Animations"},
                                              {"", "Particles"},
                                              {"Interface", "HUD"},
                                              {"", "Chat"},
                                              {"", "Language"},
                                              {"Controls", "Keyboard & Mouse"},
                                              {"", "Controller"},
                                              {"", "Touch"},
                                              {"Game", "Audio"},
                                              {"", "Appearance"},
                                              {"", "World"},
                                              {"Content", "Resource Packs"},
                                              {"", "Shader Packs"},
                                              {"System", "Storage"},
                                              {"", "Perlin"}};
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
        int scrolling = 0;
        int dropdown = -1, first = 0;
        std::string dropdownLabel, previousSearch;
        Page previous = Page::Video;
        float previousScroll = 0, scalePreview = -1;
        bool back = false, shaderEditor = false;
        int packDrag = -1;
        float packStart = 0;
        std::string editingShader, shaderError;
        float libraryScroll = 0;
        std::vector<std::pair<std::string, float>> shaderPath;
        std::shared_ptr<jshader::ShaderPackInstance> javaEditor;
        std::map<std::string, std::map<std::string, std::string>> javaDrafts;
        std::map<std::string, std::string> javaBaseline;
        std::vector<ShaderSetting> shaderOptions;
        std::vector<ShaderPreset> shaderPresets;
        int MovableCount() const {
            return int(pendingResources.size()) -
                   int(!pendingResources.empty() && pendingResources.back() == programmerart::kFileName);
        }
        void MovePack(int from, int to) {
            if (from < 0 || to < 0 || from == to || std::max(from, to) >= MovableCount())
                return;
            auto name = std::move(pendingResources[from]);
            pendingResources.erase(pendingResources.begin() + from);
            pendingResources.insert(pendingResources.begin() + to, std::move(name));
            changed.set(static_cast<size_t>(Page::Resources));
        }
        void Open(Page target, float& scroll) {
            shaderEditor = false;
            shaderPath.clear();
            javaEditor.reset();
            packDrag = -1;
            if (page != target || !search.empty()) {
                previous = page;
                previousScroll = scroll;
                previousSearch = search;
                back = !search.empty();
            }
            page = target;
            search.clear();
            scroll = 0;
            dropdown = -1;
        }
        void Back(float& scroll) {
            if (shaderEditor) {
                dropdown = -1;
                if (!shaderPath.empty()) {
                    scroll = shaderPath.back().second;
                    shaderPath.pop_back();
                } else {
                    shaderEditor = false;
                    javaEditor.reset();
                    scroll = libraryScroll;
                }
                return;
            }
            page = previous;
            scroll = previousScroll;
            search = previousSearch;
            back = false;
            dropdown = -1;
        }
        std::vector<std::string> resources, shaders;
        std::chrono::steady_clock::time_point scanResources{}, scanShaders{};
        std::string pendingShader;
        std::vector<std::string> pendingResources;
        std::bitset<count> changed;
    };
    struct Popup {
        int y, visible, first;
        static Popup Place(int top, int bottom, int row, int height, int total, int first) {
            if (total <= 0)
                return {top, 0, 0};
            const int below = bottom - row - height;
            const int above = row - top;
            const int n = std::clamp(std::min(total, std::max(above, below) / 18), 1, 8);
            const int y = below >= n * 18 ? row + height : row - n * 18;
            return {std::clamp(y, top, std::max(top, bottom - n * 18)), n, std::clamp(first, 0, total - n)};
        }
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
            split = left + std::clamp(w / 4, std::min(112, w / 3), 160);
            top = margin + 25;
            footer = h - margin - 20;
            bottom = footer - 5;
            const int space = right - split - 22;
            control = std::max(50, std::min(space / 2, std::max(92, space * 39 / 100)));
            // Keep the thumb range stable as digits change during a drag.
            slider = control < 132 ? control - 2 : control - 76;
            button = std::clamp(w / 6, 53, 112);
            for (int i = 0; i < count; ++i) {
                if (*categories[i].group)
                    sideHeight += 19;
                nav[i] = sideHeight;
                sideHeight += 19;
            }
        }
        int viewport() const {
            return bottom - top - 4;
        }
        void Add(bool header, bool description) {
            row.push_back(height);
            height += header ? 20 : description ? 34 : 26;
        }
    };
}
