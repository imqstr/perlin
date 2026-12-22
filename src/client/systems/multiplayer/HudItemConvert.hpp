#pragma once
#include "client/systems/model/HudState.hpp"
#include "client/systems/multiplayer/GameSession.hpp"

namespace perlin {
    void UpdateHudItem(ui::HudItem& item, const GameSession::ItemStackInfo& info);
    ui::HudItem ToHudItem(const GameSession::ItemStackInfo& info);
}
