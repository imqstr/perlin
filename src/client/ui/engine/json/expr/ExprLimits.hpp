#pragma once
#include <cstddef>

namespace perlin::ui::engine::json {
    struct ExprLimits {
        static constexpr std::size_t SourceBytes{ 65536 };
        static constexpr std::size_t ValueBytes{ 65536 };
        static constexpr std::size_t TotalBytes{ 1024 * 1024 };
        static constexpr std::size_t Tokens{ 1024 };
        static constexpr std::size_t Depth{ 64 };
    };
} // namespace perlin::ui::engine::json
