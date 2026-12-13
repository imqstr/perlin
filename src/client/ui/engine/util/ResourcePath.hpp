#pragma once

#include <algorithm>
#include <cstddef>
#include <string_view>

namespace perlin::ui::engine {
    inline constexpr std::size_t MaxPackPath{ 1024 };

    [[nodiscard]] inline std::string_view resourceFileName(std::string_view path) {
        return path.substr(path.rfind('/') + 1);
    }

    [[nodiscard]] inline bool validPackPath(std::string_view path) {
        if (path.empty() || path.size() > MaxPackPath || path.find_first_of("\\:") != path.npos) return false;
        if (std::ranges::any_of(path, [](unsigned char c) { return c < ' '; })) return false;
        while (!path.empty()) {
            auto end = path.find('/');
            auto part = path.substr(0, end);
            if (part.empty() || part == ".." || part == ".") return false;
            if (end == path.npos) return true;
            path.remove_prefix(end + 1);
        }
        return false;
    }

} // namespace perlin::ui::engine
