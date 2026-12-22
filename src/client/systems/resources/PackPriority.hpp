#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::programmerart {
    inline constexpr std::string_view kFileName = "perlin-programmer-art.zip";
    inline void PinLast(std::vector<std::string>& packs) {
        const auto it = std::find(packs.begin(), packs.end(), kFileName);
        if (it != packs.end())
            std::rotate(it, it + 1, packs.end());
    }
}
