#pragma once
#include "client/ui/engine/UiTypes.hpp"
#include "client/ui/engine/json/controls/ControlTree.hpp"
#include "client/ui/engine/json/input/WidgetStateArt.hpp"
#include "client/ui/engine/json/layout/LayoutEngine.hpp"
#include <cmath>
#include <cstdint>
#include <glm/vec2.hpp>
#include <string_view>
#include <variant>
namespace perlin::ui::engine::draw {
    inline bool controlFlag(const json::ControlNode& node, std::string_view name) {
        auto it = node.mProperties.find(name);
        if (it == node.mProperties.end()) return false;
        if (auto b = std::get_if<bool>(it->second.scalar())) return *b;
        auto i = std::get_if<std::int64_t>(it->second.scalar());
        return i && *i != 0;
    }
    inline bool batchSubtree(const json::ControlNode& node, const json::LayoutResult* box) {
        if (!node.mVisible || (!node.mEnabled && !json::drawsLockedState(node)) || !box || !box->mVisible) return false;
        constexpr float ParentClipAreaThreshold{ 0x1p-23f };
        const auto& clip = box->mParentClip;
        if (clip.mSize.x * clip.mSize.y < ParentClipAreaThreshold || !controlFlag(node, "clips_children")) return true;
        const auto inside = [](glm::vec2 p, const UiRect& r) {
            return p.x >= r.mOrigin.x && p.y >= r.mOrigin.y && p.x <= r.mOrigin.x + r.mSize.x && p.y <= r.mOrigin.y + r.mSize.y;
        };
        const auto& r = box->mRect;
        return inside(r.mOrigin, clip) || inside(r.mOrigin + r.mSize, clip)
               || inside({ r.mOrigin.x + r.mSize.x, r.mOrigin.y }, clip) || inside({ r.mOrigin.x, r.mOrigin.y + r.mSize.y }, clip)
               || inside(clip.mOrigin + .5f * clip.mSize, r);
    }
    inline bool batchEntry(const json::LayoutResult& box) {
        auto rounded = [](glm::vec2 v) { return glm::dvec2{ std::round(double(v.x)), std::round(double(v.y)) }; };
        auto p = rounded(box.mRect.mOrigin), s = rounded(box.mRect.mSize), c = rounded(box.mClip.mOrigin),
             z = rounded(box.mClip.mSize);
        return z.x == 0 || z.y == 0 || (p.x <= c.x + z.x && p.y <= c.y + z.y && p.x + s.x >= c.x && p.y + s.y >= c.y);
    }
} // namespace perlin::ui::engine::draw
