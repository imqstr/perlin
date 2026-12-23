#pragma once
#include "client/systems/multiplayer/HudItemConvert.hpp"
#include "client/screen/OverlayScreen.hpp"
#include "client/screen/ScreenHost.hpp"
#include "client/systems/bindings/KeyMapping.hpp"
#include "client/systems/input/InputManager.hpp"
#include "client/systems/model/HudState.hpp"
#include "client/systems/multiplayer/GameSession.hpp"

#include <glm/glm.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace perlin::ui {
    class Hud;
}

namespace perlin::screen {
    glm::vec2 PointerOrPreview(const Input& input);
    bool IsEscape(const InputManager::Typed& typed);
    bool EscapeTyped(const std::vector<InputManager::Typed>& typed);
    bool MatchesBinding(const Options& options, const InputManager::Typed& event, Action action);
    void DumpGenerated(const std::string& relative, std::string_view text);
    void CloseOverlay(const Host& host, ui::Hud& hud, OverlayScreen& screen);
    // The world the open screens belong to goes away, and the game gets the overlay and the input back.
    void LeaveWorldScreens(const Host& host, ui::Hud& hud, GameSession* live);
    void CenterCursorForGui(const Host& host);
}
