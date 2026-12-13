#pragma once

#include <cstdint>
#include <string>

#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

namespace perlin::ui::engine::content {
    struct NineSlice {
        glm::vec4 mMargins{};
        glm::vec2 mBaseSize{};

        [[nodiscard]] glm::vec4 marginsLeftTopRightBottom() const noexcept {
            return this->mMargins;
        }
    };

    struct FontPageKey {
        std::string mPath{};
        std::uint32_t mPackIndex{};
        bool operator==(const FontPageKey&) const = default;
    };
} // namespace perlin::ui::engine::content
