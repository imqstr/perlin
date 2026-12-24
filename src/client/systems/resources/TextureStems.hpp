#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>

namespace perlin::texture_stems {
    // How long the ending of an image or a texture set is, or 0 for any other file name.
    inline size_t EndingLength(std::string_view name) {
        constexpr std::string_view set = ".texture_set.json";
        if (name.size() > set.size() && name.ends_with(set))
            return set.size();
        const size_t dot = name.rfind('.');
        if (dot == std::string_view::npos || dot == 0)
            return 0;
        const std::string_view ending = name.substr(dot);
        return ending == ".png" || ending == ".tga" ? ending.size() : 0;
    }

    // Where the path inside `directory` starts in the generic text of a file found under it.
    inline size_t InsideStart(const std::filesystem::path& directory) {
        return (directory / "x").generic_string().size() - 1;
    }
}
