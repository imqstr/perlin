#pragma once
#include "client/ui/engine/UiEvents.hpp"
#include "client/ui/engine/json/custom/HudPainter.hpp"
#include "client/ui/engine/json/custom/ICustomRenderer.hpp"
#include <string_view>
namespace perlin::ui::engine::json {
    void registerHudRenderers(CustomRendererRegistry& registry, HudRenderServices services);
    bool nativeHudEvent(std::string_view renderer, HudControlRole role);
} // namespace perlin::ui::engine::json
