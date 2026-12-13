#pragma once
#include "client/ui/engine/pch.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace perlin::ui::engine {
    inline constexpr std::string_view SectionSign{ "\xC2\xA7" };

    std::optional<char> firstColorCode(std::string_view text);
    std::string stripFormattingCodes(std::string_view text);
} // namespace perlin::ui::engine
