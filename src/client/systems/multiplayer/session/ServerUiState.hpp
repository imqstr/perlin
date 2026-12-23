#pragma once
#include "client/systems/hud/CommandInfo.hpp"
#include "client/systems/multiplayer/TitleTextState.hpp"
#include "network/java/JavaChat.hpp"

#include "client/systems/multiplayer/session/ScoreboardRanking.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/systems/multiplayer/BookDocument.hpp"
#include "client/systems/multiplayer/DduiState.hpp"
#include "network/java/JavaWindows.hpp"
#include "util/SnapshotCache.hpp"
#include "client/systems/multiplayer/GuiDataState.hpp"

#include <array>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace perlin {
    class BlockEntityStore;
}

namespace perlin::session {
    struct ServerUiState {
        bool ReadDduiScreen(const ui::DduiScreen& screen, json::Value& out, uint64_t& revision) const;
        bool DduiScreenIsOpen(uint32_t id) const;
        GuiDataState::Flash PickItemFlash() const;
        InventoryUiOptions InventoryOptions() const;
        FurnaceUiOptions FurnaceOptions(int type) const;
        std::vector<LocatorWaypoint> LocatorWaypoints() const;
        std::map<int64_t, std::optional<glm::vec3>> TrackedPlayerLocations() const;
        uint32_t CommandsVersion() const;
        size_t PlayerCount() const;
        std::vector<ui::CommandInfo> Commands() const;
        std::vector<TabPlayer> PlayerList() const;
        std::vector<std::string> PlayerNames() const;
        // The skin the server makes the local player wear, null while the player keeps its own.
        std::shared_ptr<const entity::SkinData> OwnSkin() const;
        uint32_t HiddenHud() const;
        CommandResult LastCommandResult() const;
        TitleTextState CurrentTitle() const;
        std::optional<MapView> Map(int64_t id) const;
        // Minus one while the player list does not have the player.
        int Permission(int64_t uniqueId) const;
        ScoreboardView RankScores(const std::string& objective, ScoreTieBreak order) const;

        bool TakeToast(ServerToast& out);
        bool TakeServerForm(ServerForm& out);
        bool TakeFormClosed();
        bool TakeDduiScreen(ui::DduiScreen& out);

        // Signs are edited in a form of the client, with an ID that no server form has.
        static bool IsSignForm(uint32_t id);
        void OpenSignForm(const BlockEntityStore& blocks, const SignEditRequest& sign);
        std::optional<SignEditRequest> TakeSignForm(uint32_t id);

        bool TakeBook(book::Document& out, uint64_t worldSerial);
        bool BookOpen(uint64_t token, uint64_t worldSerial) const;
        void CancelBook(uint64_t token);

        void CloseForms();
        void DropForms();
        void Reset();

        std::map<uint32_t, SignEditRequest> signForms;
        uint32_t signFormSerial = 0;
        std::map<int, std::map<int, int>> windowData;
        std::map<int64_t, MapView> maps;
        std::map<int64_t, std::chrono::steady_clock::time_point> mapRequests;
        std::deque<ServerForm> pendingForms;
        struct OpenBookState {
            book::Document original;
            java::BookState javaBook;
            int slot = 0;
            uint64_t world = 0, revision = 0, epoch = 0;
            bool pending = true;
        };
        std::optional<OpenBookState> openBook;
        uint64_t bookSerial = 0;

        ui::DduiState dduiState;
        std::deque<ui::DduiScreen> pendingDdui;
        std::set<uint32_t> openDdui;
        bool formClosed = false;
        std::vector<BossBar> bossBars;
        struct Objective {
            std::string name, display;
            int sortOrder = 0;
        };
        std::map<std::string, Objective> objectives;
        std::string sidebarObjective;
        struct ScoreKey {
            std::string objective;
            int64_t id = 0;
            bool operator<(const ScoreKey& o) const;
        };
        struct ScoreValue {
            std::string name;
            int32_t score = 0;
            int64_t entity = 0;
        };
        std::map<ScoreKey, ScoreValue> scoreValues;
        SnapshotCache<ScoreboardView> scoreboardCache;
        std::map<int64_t, int64_t> scoreIdentities;
        std::deque<ServerToast> toasts;
        GuiDataState guiData;
        InventoryUiOptions inventoryUiOptions;
        std::array<FurnaceUiOptions, 3> furnaceUiOptions{};

        uint32_t hiddenHud = 0;

        std::vector<TabPlayer> tabPlayers;
        std::shared_ptr<const entity::SkinData> ownSkin;
        std::set<std::string> chatCompletions;
        std::string javaTabHeader, javaTabFooter;
        std::map<int64_t, int> permByUid;

        std::vector<ui::CommandInfo> commands;
        uint32_t commandVersion = 0;

        CommandResult commandResult;

        std::vector<LocatorWaypoint> locatorWaypoints;
        std::map<int64_t, std::optional<glm::vec3>> trackedPlayerLocations;

        TitleTextState titleText;
    };

    // Packet handlers add events. The frame loop takes whole buffers.
    struct EventInbox {
        std::vector<java::RichChat> chat;
        std::vector<SoundRequest> sounds;
        std::vector<ParticleEvent> particles;
    };
}
