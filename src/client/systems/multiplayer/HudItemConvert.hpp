#pragma once
#include "client/systems/hud/HudState.hpp"
#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    void UpdateHudItem(ui::HudItem& item, const session::ItemStackInfo& info);
    ui::HudItem ToHudItem(const session::ItemStackInfo& info);
}
