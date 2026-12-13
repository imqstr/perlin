#pragma once
#include "client/ui/engine/json/custom/HudPainter.hpp"
namespace perlin::ui::engine::json {
    void registerHudStatus(CustomRendererRegistry& registry, HudRenderServices services);
} // namespace perlin::ui::engine::json
