#include "client/systems/multiplayer/java/GameSession.hpp"
#include "client/systems/multiplayer/java/shared/JavaSessionInternal.hpp"
#include "client/systems/multiplayer/java/shared/PacketSupport.hpp"
#include "network/java/JavaChat.hpp"
#include "network/java/JavaTarget.hpp"
#include "util/Log.hpp"
#include "world/level/block/BlockPalette.hpp"

#include <algorithm>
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
        advancements1122.Clear();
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
        dimensions.clear();
        dimension = {.bottom = 0, .sections = 16};
        game.javaScreens.CancelPack();
        modernBlocks.clear();
        worldKey.clear();
        chatHistory = {};
        chatSigner = {};
        state1201 = {};
        advancementTree.reset();
        trims = {};
        recipeOutputs.clear();
        chatPeers.clear();
        secureChat = false;
        sequence = playerState = menuState = 0;
        joined = false;
        skyLight = true;
        wireDimension = 0;
        ResetPlayExtras(true);
        ClearSkinRequests();
        game.BlockChanges().crackStates.clear();
        game.ServerUi().tabPlayers.clear();
        game.ServerUi().chatCompletions.clear();
        game.ServerUi().javaTabHeader.clear();
        game.ServerUi().javaTabFooter.clear();
        game.javaPlayer.ResetAttributes();
        sprintState.reset();
        blocksKnown.fill(false);
        creativeSnapshot = {};
        commandMinecarts.clear();
        appearanceCache.clear();
        game.javaSession->ResetMovement();
        ResetMovementHistory();
        game.Movement().DismountJava();
        ResetWorldExtras();
        scoreIds.clear();
        teamWarningAt = {};
        teams.Clear();
        game.ServerUi().bossBars.clear();
        bossIds.clear();
        bossSerial = 0;
        displayObjectives = {};
        game.ServerUi().objectives.clear();
        game.ServerUi().scoreValues.clear();
        game.ServerUi().sidebarObjective.clear();
        game.ServerUi().scoreboardCache.Invalidate();
        inventory = {};
        game.javaSession->Rules().prepareInventory(inventory);
        creativeTabs = {};
        game.Cooldowns().running.Clear();
        slotViewCache = {};
        game.javaInventory.ResetWindow();
        serverClosed = false;
        game.Cooldowns().running.Clear();
        slotViewCache = {};
        game.javaInventory.ResetWindow();
        serverClosed = false;
    }

    void java::PlayState::ResetPlayExtras(bool newConnection) {
        cameraEntity = 0;
        game.javaWorld.SetSleeping(game.Movement().runtimeId, false);
        for (const auto& [eid, at] : lightning)
            game.Entities().RemoveRuntime(eid);
        lightning.clear();
        border = {};
        combat = {};
        attachedRockets.clear();
        completion.reset();
        completionPending.reset();
        if (newConnection) {
            plugins = {};
            statistics.clear();
            game.ServerUi().maps.clear();
        }
    }

    void java::PlayState::PrepareProtocol(java::Version version) {
        game.Connection().SetProtocol(static_cast<int>(version));
        game.NetLevel().SetJavaProtocol(static_cast<uint32_t>(version));
        game.Loading().grantedRadius = game.Loading().chunkRadius;
        ResetConnection();
        game.Palette().SetSequential(false);
    }

    void java::PlayState::OpenReplay(const std::string& name, const std::string& uuid,
                                     Connection::Sink sink) {
        PrepareProtocol(game.javaSession->Protocol());
        game.javaSession->OpenReplay(name, uuid, std::move(sink));
    }

    bool java::PlayState::Connect(const std::string& host, uint16_t port) {
        auto& connection = game.Connection();

        if (game.Connection().Cancelled())
            return false;
        if (!authorize && !java::Loopback(host)) {
            game.Connection().Fail(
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
            game.Connection().Fail("Unsupported Java protocol");
            return false;
        }
        connection.gameVersion = std::string(profile->name);
        PrepareProtocol(javaVersion);
        game.Connection().stage = perlin::session::ConnectionStage::Connecting;
        Log("java", "connecting to {} (protocol {})", connection.serverAddress,
            static_cast<int>(javaVersion));
        if (!game.javaSession->Open(host, port, game.Connection().playerName, authorize, profileId)) {
            game.Connection().Fail(Transport()->Error().empty() ? "Invalid Java address or username"
                                                                : Transport()->Error());
            return false;
        }
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        while (!game.Connection().Cancelled() && !game.Connection().InGame() && !game.Connection().Failed()) {
            game.Update();
            if (std::chrono::steady_clock::now() > deadline) {
                game.Connection().Fail("Java world login timed out");
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        return !game.Connection().Cancelled() && game.Connection().InGame();
    }

    void java::PlayState::Update() {
        auto& stats = game.Stats();

        auto* transport = Transport();
        if (!transport || game.Connection().stage == perlin::session::ConnectionStage::Disconnected ||
            game.Connection().Failed())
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
                game.Entities().RemoveRuntime(it->first);
                it = lightning.erase(it);
            } else
                ++it;
        }
        stats.txPackets = transport->TxPackets();
        stats.txBytes = transport->TxBytes();
        stats.SetJavaTotals(transport->RxBytes(), transport->RxPackets());
        if (transport->GetState() == java::Connection::State::Failed) {
            auto reason = java_session_detail::Chat(transport->Error());
            game.Connection().report.SetDisconnect(-1, reason, true);
            game.Connection().Fail(reason);
            Log("java", "{}", reason);
        }
    }

    java::Connection* java::PlayState::Transport() const {
        return game.javaSession ? game.javaSession->Transport() : nullptr;
    }
}
