#pragma once
#include "client/ui/engine/json/controls/ControlComponents.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <cstdint>
#include <optional>
#include <string_view>
namespace perlin::ui::engine::json {
    const text::TextLayout& labelLayout(
        const ControlTree& tree, ControlIndex id, text::FontSystem& fonts, float wrapWidth, float maxHeight, std::uint32_t color,
        std::optional<std::string_view> display = {}
    );
}
