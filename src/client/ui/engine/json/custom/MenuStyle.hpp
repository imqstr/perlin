#pragma once
#include "client/ui/engine/MenuState.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include "client/ui/engine/text/FontSystem.hpp"
#include "client/ui/engine/text/TextLayout.hpp"
#include <algorithm>
namespace perlin::ui::engine::json {
    inline const MenuState* menuState(const CustomContext& c) {
        return c.mInputs.mHud ? c.mInputs.mHud->mMenu.get() : nullptr;
    }
    inline text::TextStyle menuStyle(const CustomContext& c, text::FontSystem& fonts) {
        text::TextStyle style;
        style.mFont = text::FontAccess::font(fonts, hudString(c, "font_type", "default"));
        style.mSize = std::clamp(hudNumber(c, "font_scale_factor", 1.f), 0.f, 256.f);
        style.mColor = 0xffffffffu;
        return style;
    }
} // namespace perlin::ui::engine::json
