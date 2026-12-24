#pragma once

#include "client/systems/camera/CameraEffects.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/multiplayer/DduiState.hpp"
#include "client/systems/multiplayer/InventorySnapshots.hpp"
#include "client/systems/multiplayer/ItemCooldowns.hpp"
#include "client/systems/multiplayer/ModChannelQueue.hpp"
#include "client/systems/multiplayer/PackDownloader.hpp"
#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "client/systems/multiplayer/TitleTextState.hpp"
#include "client/systems/multiplayer/session/BlockChanges.hpp"
#include "client/systems/multiplayer/session/CarriedItems.hpp"
#include "client/systems/multiplayer/session/ConnectionState.hpp"
#include "client/systems/multiplayer/session/InventoryActions.hpp"
#include "client/systems/multiplayer/session/LoadingProgress.hpp"
#include "client/systems/multiplayer/session/LocalPlayerState.hpp"
#include "client/systems/multiplayer/session/MovementState.hpp"
#include "client/systems/multiplayer/session/NetworkStats.hpp"
#include "client/systems/multiplayer/session/PacketObservers.hpp"
#include "client/systems/multiplayer/session/PlayerActions.hpp"
#include "client/systems/multiplayer/session/ScoreboardRanking.hpp"
#include "client/systems/multiplayer/session/ServerUiState.hpp"
#include "client/systems/multiplayer/session/VersionRules.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "client/systems/multiplayer/session/WorldState.hpp"
#include "client/systems/resources/SkinLoader.hpp"
#include "network/xbox/Auth.hpp"
#include "network/bedrock/PlayerConstants.hpp"
#include "network/java/JavaChat.hpp"
#include "protocol/Packets.hpp"
#include "util/Platform.hpp"
#include "util/ServerAddress.hpp"
#include "world/level/Level.hpp"

#include <array>
#include <atomic>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <thread>
#include <tuple>
#include <utility>
#include <vector>

namespace perlin {

    class BlockPalette;
    struct MovementProtocolTestAccess;
    struct ChunkPipelineTestAccess;

    enum class SessionEdition { Bedrock, Java };

    // What a connection to a server has in every edition. bedrock::GameSession and java::GameSession
    // add the protocol; a connection creates one of them.
    class GameSession {
        friend struct MovementProtocolTestAccess;

    public:
        virtual ~GameSession() = default;

        GameSession(const GameSession&) = delete;
        GameSession& operator=(const GameSession&) = delete;

        const session::ConnectionState& Connection() const {
            return connectionState;
        }
        session::ConnectionState& Connection() {
            return connectionState;
        }
        const session::NetworkStats& Stats() const {
            return networkStats;
        }
        session::NetworkStats& Stats() {
            return networkStats;
        }
        const session::LocalPlayerState& Player() const {
            return playerState;
        }
        session::LocalPlayerState& Player() {
            return playerState;
        }
        const session::MovementState& Movement() const {
            return motionState;
        }
        session::MovementState& Movement() {
            return motionState;
        }
        const session::WorldState& World() const {
            return worldState;
        }
        session::WorldState& World() {
            return worldState;
        }
        const session::LoadingProgress& Loading() const {
            return loadProgress;
        }
        session::LoadingProgress& Loading() {
            return loadProgress;
        }
        session::BlockChanges& BlockChanges() {
            return blockChanges;
        }
        const session::CarriedItems& Carried() const {
            return carriedItems;
        }
        session::CarriedItems& Carried() {
            return carriedItems;
        }
        const session::Cooldowns& Cooldowns() const {
            return cooldowns;
        }
        session::Cooldowns& Cooldowns() {
            return cooldowns;
        }
        const session::ServerUiState& ServerUi() const {
            return serverUi;
        }
        session::ServerUiState& ServerUi() {
            return serverUi;
        }

        virtual session::PlayerActions& Actions() = 0;
        virtual void PlayEmote(emotes::Id) {}
        bool CanPlayEmotes() const;
        virtual session::InventoryActions& Inventory() = 0;

        // Connection and identity
        [[nodiscard]] virtual SessionEdition gameEdition() const noexcept = 0;
        [[nodiscard]] const session::VersionRules& Rules() const noexcept {
            return *rules;
        }
        virtual bool Connect(const std::string& host, uint16_t port) = 0;
        virtual void Update() = 0;
        virtual void StartRequestedTransfer() {}
        virtual void Disconnect() = 0;
        virtual void Retire();
        virtual bool RequestReconnect() {
            return false;
        }
        virtual std::string ServerBrand() const {
            return {};
        }
        virtual PackDownloader::Progress PackProgress() const {
            return {};
        }
        virtual std::vector<PackDownloader::PackFile> ServerPackFiles() const {
            return {};
        }

        // World and chunks

        Level& NetLevel();
        BlockEntityStore& BlockEntities();
        const BlockEntityStore& BlockEntities() const;
        // One tick for the lids of chests and shulker boxes.
        void TickLids();
        entity::EntityTracker& Entities();
        CameraEffects& Camera();
        virtual bool ChunkWorkIdle() {
            return true;
        }
        virtual bool ColumnSettled(int cx, int cz) const = 0;
        // Asks for at most that many more pieces of the chunks in view.
        virtual void RequestChunks(int) {}
        virtual void ReloadChunks() {}
        virtual std::optional<std::array<double, 4>> WorldBorder() const {
            return std::nullopt;
        }
        virtual bool ServerAuthoritativeBlockBreaking() const {
            return true;
        }
        // Blocks that fall with the one the player broke, until the server confirms them.
        virtual void NoteBrokenSupport(int, int, int, std::vector<std::pair<int, uint16_t>>) {}

        virtual void RequestChunkRadiusNow() = 0;

        // Local player
        // Protocol 5 is "default", not Survival. Resolve it once here for all
        // UI, inventory, player physics and mod consumers of the local mode.
        int GameType() const;
        bool Spectator() const;

        // Movement and vehicles
        // Whether the local player ticks yet.
        virtual bool PlayerInWorld() const {
            return Loading().Initialized();
        }
        // The actor whose eyes the player looks through, or zero.
        virtual uint64_t WatchedActor() const {
            return 0;
        }

        // Inventory and equipment
        void PumpInventory();
        virtual std::vector<std::string> ItemNameList() const {
            return {};
        }
        virtual std::vector<session::RecipeEntry> GetRecipes(int side) const = 0;

        virtual bool TakeHorseOpened() {
            return false;
        }
        bool CanUseOffhand() const {
            return Rules().offhand || Carried().offhandParity;
        }
        virtual bool HeldItemUseOnCooldown() const = 0;
        virtual bool HeldItemIsChargedCrossbow() const {
            return false;
        }
        // Item startup gates only. The caller supplies its water/rain state and
        // keeps attempted transactions independent from local use prediction.
        virtual bool CanStartUsingHeldItem(bool inWaterOrRain) const;
        virtual int HeldItemEnchantLevel(int id) const = 0;

        // Messages and events
        // Script messages (ScriptMessagePacket): the carrier of the Perlin mod channel. The server
        // sends "perlin:<channel>" ones to client mods; the rest are the scripting API's own.
        using ScriptMessage = ModChannelQueue::Message;
        using SoundRequest = session::SoundRequest;
        using ParticleEvent = session::ParticleEvent;

        virtual bool SendChat(const std::string& message) = 0;
        std::vector<java::RichChat> TakeChat();
        virtual bool SendCommand(const std::string& command) = 0;
        // Command completion by the server, for the versions whose client does not complete itself.
        using Completion = std::pair<std::string, std::vector<std::string>>;
        virtual bool RequestCompletion(const std::string&) {
            return false;
        }
        virtual std::optional<Completion> TakeCompletion() {
            return std::nullopt;
        }
        virtual bool SendSettingsCommand(const std::string&) {
            return false;
        }
        virtual bool SendScriptMessage(const std::string& id, const std::string& data) = 0;
        std::vector<ScriptMessage> TakeScriptMessages();
        virtual bool SendSkinUpdate() {
            return false;
        }
        std::vector<SoundRequest> TakeSounds();
        std::vector<ParticleEvent> TakeParticles();

        // Server interface

        bool SendFormResponse(uint32_t id, const std::string* data, bool busy);
        virtual bool SendDduiUpdate(const ui::DduiScreen&, const std::string&, const json::Value&) {
            return false;
        }
        virtual bool CloseDduiScreen(uint32_t, const std::string&) {
            return false;
        }
        virtual bool SendSignText(int x, int y, int z, bool front, const std::string& text) = 0;

        bool OpenHeldBook();
        bool FinishBook(const book::Document& document, bool sign);
        bool RunBookCommand(uint64_t token, size_t page, size_t action);

        virtual std::vector<session::BossBar> BossBars() const;
        std::shared_ptr<const session::ScoreboardView> ScoreboardSnapshot() const;
        virtual void RequestMapIfMissing(int64_t) {}

        // Local actors
        uint64_t SpawnLocalActor(const std::string& owner, const entity::LocalActor& actor);
        bool UpdateLocalActor(const std::string& owner, uint64_t id, const entity::LocalActor& actor);
        bool RemoveLocalActor(const std::string& owner, uint64_t id);
        std::optional<entity::LocalActor> FindLocalActor(const std::string& owner, uint64_t id) const;
        std::vector<std::pair<uint64_t, entity::LocalActor>> LocalActors(const std::string& owner) const;
        void SweepLocalActors(const std::set<std::string>& running);
        void ClearLocalActors();

        // Packet observers and replay
        using PacketHandler = session::PacketObservers::PacketHandler;
        using RecordTap = session::PacketObservers::RecordTap;
        using SentTap = session::PacketObservers::SentTap;
        using ReplayClientEvent = session::ReplayClientEvent;

        void SetPacketHandler(PacketHandler h);
        void SetDroppedPackets(std::vector<uint32_t> ids);
        void SetDroppedOutgoing(std::vector<uint32_t> ids);
        static const char* PacketName(uint32_t id);
        virtual bool SendRaw(uint32_t, const std::vector<uint8_t>&) {
            return false;
        }
        void InjectIncoming(uint32_t id, const std::vector<uint8_t>& body);
        void SetRecordTap(RecordTap t);
        void SetSentTap(SentTap t);

        // While set, a change of dimension leaves the blocks alone: the world was kept from later on in
        // the replay, and these packets only catch the rest of the session up with it.
        void ReplayRetainWorld(bool retain);
        virtual void StopRecordingBlobs() {}
        bool IsReplay() const;
        // Takes the blocks of another session of the same recording.
        virtual void AdoptWorld(GameSession& source);
        virtual void ReplayEpoch(int64_t epoch);
        bool ReplayCanRewind(int64_t epoch) const;
        virtual bool ReplayRewindWorld(int64_t epoch);
        virtual void InjectClientPacket(uint32_t id, const std::vector<uint8_t>& body) = 0;
        void TakeReplayClientEvents(std::vector<ReplayClientEvent>& out);

    protected:
        explicit GameSession(BlockPalette& palette);

        using OpenBookState = session::ServerUiState::OpenBookState;
        enum class HeldBook { None, Unreadable, Readable };
        virtual HeldBook ReadHeldBook(OpenBookState& book) const = 0;
        // The item in the slot is still the one that the book was read from.
        virtual bool HoldsBook(const OpenBookState& book) const = 0;
        virtual bool SendBook(const OpenBookState& book, const book::Document& document,
                              std::vector<book::Page> pages, bool sign) = 0;
        virtual bool AnswerForm(uint32_t id, const std::string* data, bool busy) = 0;
        virtual session::ScoreboardView ReadScoreboard() const = 0;
        virtual void HandleInjected(uint32_t id, const std::vector<uint8_t>& body) = 0;

        void RecordLocalActor(uint64_t id, bool removed, const entity::LocalActor& actor = {});

        void PushChat(const std::string& line);
        void PushRichChat(java::RichChat line);
        void PushSound(SoundRequest request);
        void PushParticle(ParticleEvent event);

        BlockPalette& blockPalette;
        BlockEntityStore blockEntities;
        CameraEffects cameraEffects;

        session::EventInbox inbox;
        ModChannelQueue scriptMessages;
        const session::VersionRules* rules = &session::bedrockRules;

        session::PacketObservers observers;
        Level netLevel;

        entity::EntityTracker entities;
        struct OwnedLocalActor {
            std::string owner;
            entity::LocalActor actor;
        };
        std::map<uint64_t, OwnedLocalActor> localActors;

    private:
        session::ConnectionState connectionState;
        session::NetworkStats networkStats;
        session::LocalPlayerState playerState;
        session::MovementState motionState;
        session::WorldState worldState;
        session::LoadingProgress loadProgress;
        session::BlockChanges blockChanges;
        session::CarriedItems carriedItems;
        session::Cooldowns cooldowns;
        session::ServerUiState serverUi;
    };

}
