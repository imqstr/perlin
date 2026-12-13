#pragma once
#include <cstddef>
#include <span>
#include <string_view>

namespace perlin::ui::engine {
    [[nodiscard]] inline std::string_view byteText(std::span<const std::byte> bytes) noexcept {
        if (bytes.empty()) return {};
        return { reinterpret_cast<const char*>(bytes.data()), bytes.size() };
    }
} // namespace perlin::ui::engine
