#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include <algorithm>
#include <cmath>
#include <glm/vec2.hpp>
namespace perlin::ui::engine::json {
    inline constexpr float LayoutLimit{ 16777216.f };
    inline float layoutNumber(double v) {
        if (std::isnan(v)) return 0.f;
        return static_cast<float>(std::clamp(v, -static_cast<double>(LayoutLimit), static_cast<double>(LayoutLimit)));
    }
    inline glm::vec2 layoutPoint(glm::vec2 v) {
        return { layoutNumber(v.x), layoutNumber(v.y) };
    }
    inline glm::vec2 layoutSize(glm::vec2 v) {
        return { std::max(0.f, layoutNumber(v.x)), std::max(0.f, layoutNumber(v.y)) };
    }
    inline bool sameRect(UiRect a, UiRect b) {
        return a.mOrigin == b.mOrigin && a.mSize == b.mSize;
    }
    inline bool visibleGeometry(const UiRect& rect, const UiRect& clip, float epsilon) {
        return rect.mSize.x > 0 && rect.mSize.y > 0 && double(rect.mSize.x) * rect.mSize.y > epsilon && clip.mSize.x > 0
               && clip.mSize.y > 0 && rect.mOrigin.x < clip.mOrigin.x + clip.mSize.x
               && rect.mOrigin.y < clip.mOrigin.y + clip.mSize.y && rect.mOrigin.x + rect.mSize.x > clip.mOrigin.x
               && rect.mOrigin.y + rect.mSize.y > clip.mOrigin.y;
    }
    inline UiRect intersectLayout(UiRect a, UiRect b) {
        const glm::vec2 origin{ std::max(a.mOrigin.x, b.mOrigin.x), std::max(a.mOrigin.y, b.mOrigin.y) };
        return { layoutPoint(origin),
                 layoutSize(
                     { std::min(a.mOrigin.x + a.mSize.x, b.mOrigin.x + b.mSize.x) - origin.x,
                       std::min(a.mOrigin.y + a.mSize.y, b.mOrigin.y + b.mSize.y) - origin.y }
                 ) };
    }
} // namespace perlin::ui::engine::json
