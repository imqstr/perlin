#pragma once
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"

namespace perlin::ui::engine::json {
    void registerHudOverlays(CustomRendererRegistry& registry, HudRenderServices services);
} // namespace perlin::ui::engine::json
