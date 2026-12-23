#include "client/systems/multiplayer/session/ServerUiState.hpp"

namespace perlin::session {
    bool ServerUiState::ScoreKey::operator<(const ScoreKey& o) const {
        return objective != o.objective ? objective < o.objective : id < o.id;
    }

    void ServerUiState::CloseForms() {
        pendingForms.clear();
        formClosed = true;
    }

    bool ServerUiState::ReadDduiScreen(const ui::DduiScreen& screen, json::Value& out,
                                       uint64_t& revision) const {
        const auto* value = dduiState.Read(screen.StoreName(), ui::DduiState::kVariableProperty);
        if (!value || !value->IsObject() || !openDdui.contains(screen.formId))
            return false;
        if (revision != dduiState.Revision())
            out = *value;
        revision = dduiState.Revision();
        return true;
    }

    bool ServerUiState::DduiScreenIsOpen(uint32_t id) const {
        return openDdui.contains(id);
    }

    GuiDataState::Flash ServerUiState::PickItemFlash() const {
        return guiData.GetFlash();
    }

    InventoryUiOptions ServerUiState::InventoryOptions() const {
        return inventoryUiOptions;
    }

    FurnaceUiOptions ServerUiState::FurnaceOptions(int type) const {
        return type >= 1 && type <= 3 ? furnaceUiOptions[static_cast<size_t>(type - 1)] : FurnaceUiOptions{};
    }

    std::vector<LocatorWaypoint> ServerUiState::LocatorWaypoints() const {
        return locatorWaypoints;
    }

    std::map<int64_t, std::optional<glm::vec3>> ServerUiState::TrackedPlayerLocations() const {
        return trackedPlayerLocations;
    }

    uint32_t ServerUiState::CommandsVersion() const {
        return commandVersion;
    }

    size_t ServerUiState::PlayerCount() const {
        return tabPlayers.size();
    }

    std::vector<ui::CommandInfo> ServerUiState::Commands() const {
        return commands;
    }

    std::vector<TabPlayer> ServerUiState::PlayerList() const {
        return tabPlayers;
    }

    std::vector<std::string> ServerUiState::PlayerNames() const {
        std::vector<std::string> out;
        out.reserve(tabPlayers.size() + chatCompletions.size());
        for (const auto& p : tabPlayers)
            out.push_back(p.name);
        out.insert(out.end(), chatCompletions.begin(), chatCompletions.end());
        return out;
    }

    std::shared_ptr<const entity::SkinData> ServerUiState::OwnSkin() const {
        return ownSkin;
    }

    uint32_t ServerUiState::HiddenHud() const {
        return hiddenHud;
    }

    CommandResult ServerUiState::LastCommandResult() const {
        return commandResult;
    }
}
