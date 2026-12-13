#pragma once

#include <string_view>

namespace perlin::ui::engine::content {
    [[nodiscard]] inline bool isLocalizedFontPath(std::string_view path) {
        constexpr std::string_view Texts{ "texts/" };
        if (!path.starts_with(Texts)) return false;
        path.remove_prefix(Texts.size());
        const auto end = path.find('/');
        return end != path.npos && end != 0 && path.substr(end).starts_with("/font/");
    }
    [[nodiscard]] inline bool isFontPath(std::string_view path) {
        return path.starts_with("font/") || isLocalizedFontPath(path);
    }
} // namespace perlin::ui::engine::content
