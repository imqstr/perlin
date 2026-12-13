#pragma once
#include "client/ui/engine/UiBehaviourSwitches.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace perlin::ui::engine::json {
    struct QrSymbol {
        static constexpr std::size_t MaxBytes{ 2953 };
        int mSide{};
        std::vector<std::uint8_t> mModules{};
        [[nodiscard]] static std::optional<QrSymbol> encode(std::string_view content, QrCorrection correction);
    };
} // namespace perlin::ui::engine::json
