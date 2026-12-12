#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/java/shared/JavaSessionInternal.hpp"
#include "client/systems/multiplayer/java/shared/PacketSupport.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaTarget.hpp"
#include "util/Log.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <algorithm>
#include <mutex>
#include <utility>
#include <chrono>
#include <thread>

namespace perlin {
    java::PlayState::PlayState(GameSession& owner) : game(owner) {}

    void java::PlayState::ClearSkinRequests() {
        skinRequests.clear();
        skinQueue.clear();
        skinCache.clear();
    }

    void java::PlayState::ResetWorldExtras() {
        lookBlock.reset();
        recipes1122.clear();
        highlightedRecipes1122.clear();
        advancements1122.Clear();
        advancementTab1122.clear();
        recipeBookOpen1122 = false;
        recipeBookFilter1122 = false;
        lastRecipe1122.reset();
    }

    void java::PlayState::ResetMovementHistory() {
        position = {};
        sentSprint = false;
        sentSneak = false;
        sentHeldSlot = 0;
        sentViewDistance = -1;
        invulnerable = false;
    }

    void java::PlayState::ResetConnection() {
        auto& uiState = game.serverUi;

        joined = false;
        skyLight = true;
        wireDimension = 0;
        ResetPlayExtras(true);
        ClearSkinRequests();
        {
            std::lock_guard lock(game.blockChanges.crackMutex);
            game.blockChanges.crackStates.clear();
        }
        {
            std::lock_guard lock(uiState.tabMutex);
            uiState.tabPlayers.clear();
            uiState.javaTabHeader.clear();
            uiState.javaTabFooter.clear();
        }
        {
            std::lock_guard lock(game.playerState.attrMutex);
            game.javaPlayer.ResetAttributesLocked();
        }
        sprintState = -1;
        blocksKnown.fill(false);
        creativeSnapshot = {};
        commandMinecarts.clear();
        appearanceCache.clear();
        game.javaSession->ResetMovement();
        ResetMovementHistory();
        game.motionState.DismountJava();
        {
            std::lock_guard lock(game.worldExtraMutex);
            ResetWorldExtras();
        }
        scoreIds.clear();
        teamWarningAt = {};
        {
            std::lock_guard lock(uiState.mutex);
            teams.Clear();
            uiState.bossBars.clear();
            bossIds.clear();
            bossSerial = 0;
            displayObjectives = {};
            uiState.objectives.clear();
            uiState.scoreValues.clear();
            uiState.sidebarObjective.clear();
            uiState.scoreboardCache.Invalidate();
        }
        {
            std::lock_guard lock(game.statusMutex);
            inventory = {};
            inventory.hasOffhand = game.IsJava1122();
            cooldowns1122.clear();
            slotViewCache = {};
            game.javaInventory.ResetWindowLocked();
            serverClosed = false;
        }
    }

    void java::PlayState::ResetPlayExtras(bool newConnection) {
        cameraEntity = 0;
        game.javaWorld.SetSleeping(game.motionState.runtimeId, false);
        for (const auto& [eid, at] : lightning)
            game.entities.RemoveRuntime(eid);
        lightning.clear();
        std::lock_guard lock(game.worldExtraMutex);
        border = {};
        combat = {};
        attachedRockets.clear();
        completion.reset();
        completionPending.reset();
        if (newConnection) {
            plugins = {};
            statistics.clear();
            game.serverUi.maps.clear();
        }
    }

    bool java::PlayState::Connect(const std::string& host, uint16_t port) {
        auto& connection = game.connectionState;

        if (game.Cancelled())
            return false;
        if (!authorize && !java::Loopback(host)) {
            game.FailConnect(
                "Select a verified Java Account before joining a remote Java server. Offline accounts are for local testing.");
            return false;
        }
        if (!game.javaSession)
            return false;
        const auto javaVersion = game.javaSession->Protocol();
        connection.serverAddress = host + ":" + std::to_string(port);
        connection.lastHost = host;
        connection.lastPort = port;
        const auto* profile = java::FindVersion(javaVersion);
        if (!profile) {
            game.FailConnect("Unsupported Java protocol");
            return false;
        }
        connection.gameVersion = std::string(profile->name);
        connection.serverProtocol = static_cast<int>(javaVersion);
        game.netLevel.SetJavaProtocol(static_cast<uint32_t>(javaVersion));
        game.loadProgress.grantedRadius = game.loadProgress.chunkRadius;
        ResetConnection();
        game.blockPalette.SetSequential(false);
        game.state = GameSession::State::Connecting;
        Log("java", "connecting to {} (protocol {})", connection.serverAddress,
            static_cast<int>(javaVersion));
        if (!game.javaSession->Open(host, port, game.playerName, authorize)) {
            game.FailConnect(Transport()->Error().empty() ? "Invalid Java address or username"
                                                          : Transport()->Error());
            return false;
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (!game.Cancelled() && game.state != GameSession::State::InGame &&
               game.state != GameSession::State::Failed) {
            game.Update();
            if (std::chrono::steady_clock::now() > deadline) {
                game.FailConnect("Java world login timed out");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return !game.Cancelled() && game.state == GameSession::State::InGame;
    }

    void java::PlayState::Update() {
        auto& stats = game.networkStats;

        auto* transport = Transport();
        if (!transport || game.state == GameSession::State::Disconnected ||
            game.state == GameSession::State::Failed)
            return;
        transport->Poll([this](uint32_t id, java::Reader& p) {
            return game.javaPackets.Handle(id, p);
        });
        if (transport->GetState() == java::Connection::State::Play) {
            game.javaInventory.Pump();
            game.javaWorld.PumpSkins();
        }
        const auto now = std::chrono::steady_clock::now();
        for (auto it = lightning.begin(); it != lightning.end();) {
            if (now >= it->second) {
                game.entities.RemoveRuntime(it->first);
                it = lightning.erase(it);
            } else
                ++it;
        }
        stats.txPackets = transport->TxPackets();
        stats.txBytes = transport->TxBytes();
        stats.SetJavaTotals(transport->RxBytes(), transport->RxPackets());
        if (transport->GetState() == java::Connection::State::Failed) {
            auto reason = java_session_detail::Chat(transport->Error());
            game.SetDisconnectInfo(-1, reason, true);
            game.FailConnect(reason);
            Log("java", "{}", reason);
        }
    }

    java::Connection* java::PlayState::Transport() const {
        return game.javaSession ? game.javaSession->Transport() : nullptr;
    }
}
