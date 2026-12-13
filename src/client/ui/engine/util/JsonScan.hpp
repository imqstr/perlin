#pragma once
#include "client/ui/engine/pch.hpp"

#include <cstddef>
#include <string_view>

namespace perlin::ui::engine {
    inline constexpr std::size_t MaxJsonDepth = 64;

    enum class JsonScan { Ok, TooDeep, Comment };

    // The bundled jsoncpp recurses without a depth limit and skips comments even in strict mode.
    [[nodiscard]] JsonScan scanJson(std::string_view text, std::size_t maxDepth = MaxJsonDepth);
    [[nodiscard]] std::string_view describeJsonScan(JsonScan scan) noexcept;
} // namespace perlin::ui::engine
