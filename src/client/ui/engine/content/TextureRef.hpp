#pragma once
#include "client/ui/engine/pch.hpp"

#include <cstdint>

namespace perlin::ui::engine::content {
    struct TextureRef {
        static constexpr std::uint16_t AnimatedBit{ 0x8000 };

        std::uint16_t mPage{};
        std::uint16_t mSlice{};

        [[nodiscard]] constexpr bool animated() const noexcept {
            return (this->mSlice & AnimatedBit) != 0;
        }

        [[nodiscard]] constexpr std::uint16_t flipbookRow() const noexcept {
            return static_cast<std::uint16_t>(this->mSlice & ~AnimatedBit);
        }

        [[nodiscard]] constexpr bool operator==(const TextureRef&) const = default;
    };

    static_assert(sizeof(TextureRef) == 4);
} // namespace perlin::ui::engine::content
