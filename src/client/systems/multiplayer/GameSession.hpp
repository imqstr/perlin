#pragma once

#include "client/systems/camera/CameraEffects.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include "client/systems/actor/EntityTracker.hpp"
#include "client/systems/multiplayer/DduiState.hpp"
#include "client/systems/multiplayer/InventorySlots.hpp"
#include "client/systems/multiplayer/InventorySnapshots.hpp"
#include "client/systems/multiplayer/ItemCooldowns.hpp"
#include "client/systems/multiplayer/ModChannelQueue.hpp"
#include "client/systems/multiplayer/MoveInput.hpp"
#include "client/systems/multiplayer/PackDownloader.hpp"
#include "client/systems/multiplayer/MovementSpeedEffect.hpp"
#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "client/systems/multiplayer/TitleTextState.hpp"
#include "client/systems/multiplayer/session/BlockChanges.hpp"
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
        enum class State {
            Disconnected,
            Connecting,
            WaitingNetworkSettings,
            WaitingPlayStatus,
            ResourcePacks,
            InGame,
            Failed,
        };

        virtual ~GameSession() = default;

        GameSession(const GameSession&) = delete;
        GameSession& operator=(const GameSession&) = delete;

        const session::LocalPlayerState& Player() const;
        const session::WorldState& World() const;
        const session::ServerUiState& ServerUi() const;
        const session::MovementState& Movement() const;
        const session::LoadingProgress& Loading() const;

        virtual session::PlayerActions& Actions() = 0;
        virtual void PlayEmote(emotes::Id) {}
        bool CanPlayEmotes() const;
        virtual session::InventoryActions& Inventory() = 0;

        // Connection and identity
        using DisconnectInfo = session::DisconnectInfo;

        [[nodiscard]] virtual SessionEdition gameEdition() const noexcept = 0;
        [[nodiscard]] const session::VersionRules& Rules() const noexcept {
            return *rules;
        }
        void SetProtocolOverride(int protocol, std::string version);
        // Whether to join a server on an older Minecraft version, with a warning, or refuse it.
        void SetJoinOlderServers(bool on);
        void SetInputDevice(InputDevice device);
        void SetFriendLease(std::shared_ptr<friendworld::Lease> lease);
        void SetAccount(std::shared_ptr<xbox::Account> a, std::string loginKey = {});
        void SetPlayerName(const std::string& name);
        const std::string& PlayerName() const;
        const std::string& PlayerUuid() const;
        void SetSkin(LoadedSkin loaded);
        const LoadedSkin& Skin() const;

        virtual bool Connect(const std::string& host, uint16_t port) = 0;
        void FailConnect(std::string error);
        virtual void Update() = 0;
        virtual void StartRequestedTransfer() {}
        virtual void Disconnect() = 0;
        // Retirement is sticky: an abandoned session must never publish another world.
        void CancelConnect() noexcept;
        bool Cancelled() const noexcept;
        virtual void Retire();
        virtual bool RequestReconnect() {
            return false;
        }
        bool Transferring() const;

        State GetState() const;
        std::string LastError() const;
        DisconnectInfo GetDisconnectInfo() const;
        std::string ServerAddress() const;
        virtual std::string ServerBrand() const {
            return {};
        }
        int ServerProtocol() const;
        std::string GameVersion() const;
        float TransportPingMs() const;
        uint64_t PacketsSent() const;
        uint64_t PacketsReceived() const;
        uint64_t BytesSent() const;
        uint64_t BytesReceived() const;

        virtual PackDownloader::Progress PackProgress() const {
            return {};
        }
        virtual std::vector<PackDownloader::PackFile> ServerPackFiles() const {
            return {};
        }

        // World and chunks
        using WorldSettings = session::WorldSettings;
        using BlockCrack = session::BlockCrack;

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
        void NoteModChunk(bool loaded, int x, int z) const;
        bool TakeBlockNamesLearned();
        virtual bool ServerAuthoritativeBlockBreaking() const {
            return true;
        }
        // Blocks that fall with the one the player broke, until the server confirms them.
        virtual void NoteBrokenSupport(int, int, int, std::vector<std::pair<int, uint16_t>>) {}
        std::vector<BlockCrack> Cracks();
        void ClearCrack(int x, int y, int z);

        void SetChunkRadius(int r);
        virtual void RequestChunkRadiusNow() = 0;
        void SetMaxViewDistance(int r);
        void SetEmbeddedPaused(bool paused);
        void SetDayCycle(bool running);
        void NoteClock(int64_t time, bool paused);
        void NoteTime(int64_t totalOrTod);

        // Local player
        using Vitals = session::Vitals;
        using EffectState = session::EffectState;
        using EffectUpdate = session::EffectUpdate;
        using MovementAttributeState = session::MovementAttributeState;
        using AttributeUpdate = session::AttributeUpdate;
        using FreezeUpdate = session::FreezeUpdate;
        using MovementFlagUpdate = session::MovementFlagUpdate;
        using MotionUpdate = session::MotionUpdate;
        using ServerMovementEffect = session::ServerMovementEffect;

        Vitals GetVitals() const;
        void ClearDeath();
        void ApplyGameTypeAbilities(int worldGameType);
        // Protocol 5 is "default", not Survival. Resolve it once here for all
        // UI, inventory, player physics and mod consumers of the local mode.
        int GameType() const;
        bool Spectator() const;
        bool NoClip() const;
        bool TakeChargedItemUseReset();
        bool TakeServerStoppedUsingItem();
        std::vector<EffectState> GetEffects() const;
        std::vector<EffectUpdate> TakeEffectUpdates();
        std::vector<ServerMovementEffect> TakeMovementEffects();

        static bool IsMovementAttribute(std::string_view name);
        static void ApplyMovementAttribute(MovementAttributeState& state,
                                           const proto::PlayerAttributesEntry& entry,
                                           std::span<const EffectState> effects);
        void ApplyAttributeUpdate(const AttributeUpdate& update);
        std::vector<AttributeUpdate> TakeAttributeUpdates();
        std::vector<FreezeUpdate> TakeFreezeUpdates();
        std::vector<MovementFlagUpdate> TakeMovementFlagUpdates();
        void SetMovementSprint(bool sprinting);
        float PredictedMovementSpeed(bool sprinting, std::optional<float> freezeStrength = std::nullopt,
                                     std::span<const EffectState> effects = {});
        static float PredictedMovementSpeed(MovementAttributeState& state, bool sprinting,
                                            std::optional<float> freezeStrength = std::nullopt,
                                            std::span<const EffectState> effects = {});
        float PredictedMovementSpeed(bool sprinting, std::optional<float> freezeStrength,
                                     MovementAttributeState& snapshot,
                                     std::span<const EffectState> effects = {});

        // Movement and vehicles
        using PlayerPose = session::PlayerPose;
        using MoveInput = movement::MoveInput;
        using ServerMotion = session::ServerMotion;
        using VehicleCorrection = session::VehicleCorrection;

        // Whether the local player ticks yet.
        virtual bool PlayerInWorld() const {
            return loadProgress.Initialized();
        }
        // The actor whose eyes the player looks through, or zero.
        virtual uint64_t WatchedActor() const {
            return 0;
        }
        void SetPose(float x, float y, float z, float yaw, float pitch);
        bool TakeServerMotion(ServerMotion& out);
        void QueueInputFlag(uint32_t flag);
        void EndBlockActionTick();
        void ArmPredictionSync();
        void SetPredictedVehicle(uint64_t runtime);
        std::optional<std::array<float, 3>> OwnSeatOffset() const;
        entity::BedrockRiderRotation OwnRiderRotation() const;
        bool TakeVehicleCorrection(VehicleCorrection& out);

        // Inventory and equipment
        using ItemStackInfo = session::ItemStackInfo;
        using InventoryView = session::InventoryView;
        using CreativeGroup = session::CreativeGroup;
        using CreativeItem = session::CreativeItem;
        using CreativeCatalog = session::CreativeCatalog;
        using RecipeEntry = session::RecipeEntry;

        void PumpInventory();
        bool InventoryIsOpen() const;
        InventoryView GetInventory() const;
        EquipmentSnapshot<ItemStackInfo> GetEquipment() const;
        void ReadEquipment(EquipmentSnapshot<ItemStackInfo>& out) const;
        std::array<ItemStackInfo, 4> GetArmor() const;
        ItemStackInfo GetArmorItem(unsigned slot) const;
        virtual std::vector<std::string> ItemNameList() const {
            return {};
        }
        CreativeCatalog Creative() const;
        uint32_t CreativeVersion() const;
        virtual std::vector<RecipeEntry> GetRecipes(int side) const = 0;
        static bool IsCraftAddr(int a);
        bool DropInventorySlot(int slot, bool whole);

        bool TakeWorkbenchOpened();
        bool WorkbenchOpen() const;
        virtual bool TakeHorseOpened() {
            return false;
        }
        bool HorseOpen() const;
        int64_t InventoryHorseEntity() const;
        bool TakeChestOpened();
        bool ContainerJustOpened() const;
        bool ChestOpen() const;

        bool previewOffhand = false;
        bool BedrockOffhandParity() const {
            return gameEdition() == SessionEdition::Bedrock && previewOffhand;
        }
        bool CanUseOffhand() const {
            return Rules().offhand || BedrockOffhandParity();
        }
        void SetUseOffhand(bool v);
        bool UsingOffhand() const;
        void SetAttackOffhand(bool v);
        void TickItemCooldowns();
        int32_t ItemCooldownTicks(std::string_view itemName) const;
        float ItemCooldownProgress(std::string_view itemName) const;
        bool ItemUseOnCooldown(std::string_view itemName) const;
        bool ItemAttackOnCooldown(std::string_view itemName) const;
        virtual bool HeldItemUseOnCooldown() const = 0;
        virtual bool HeldItemIsChargedCrossbow() const {
            return false;
        }
        // Item startup gates only. The caller supplies its water/rain state and
        // keeps attempted transactions independent from local use prediction.
        virtual bool CanStartUsingHeldItem(bool inWaterOrRain) const;
        virtual int HeldItemEnchantLevel(int id) const = 0;
        int WaterWalkSpeedEnchant() const;
        int SoulSpeedEnchant() const;
        int SwiftSneakEnchant() const;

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
        using ServerForm = session::ServerForm;
        using BossBar = session::BossBar;
        using ScoreRow = session::ScoreRow;
        using ScoreboardView = session::ScoreboardView;
        using ServerToast = session::ServerToast;
        using ScreenAnimation = session::ScreenAnimation;
        using TitleText = TitleTextState;
        using TabPlayer = session::TabPlayer;
        using LocatorWaypoint = session::LocatorWaypoint;
        using SignEditRequest = session::SignEditRequest;
        using MapView = session::MapView;
        using NpcDialogueView = session::NpcDialogueView;
        using TradeView = session::TradeView;
        static constexpr int kTotemScreenAnimation = 1000;

        bool TakeServerForm(ServerForm& out);
        bool TakeFormClosed();
        bool SendFormResponse(uint32_t id, const std::string* data, bool busy);
        bool TakeDduiScreen(ui::DduiScreen& out);
        virtual bool SendDduiUpdate(const ui::DduiScreen&, const std::string&, const json::Value&) {
            return false;
        }
        virtual bool CloseDduiScreen(uint32_t, const std::string&) {
            return false;
        }
        bool TakeSignRequest(SignEditRequest& out);
        virtual bool SendSignText(int x, int y, int z, bool front, const std::string& text) = 0;
        bool TakeNpcDialogue(NpcDialogueView& out);
        bool TakeTrade(TradeView& out);
        int WindowProperty(int window, int property, int fallback) const;

        bool OpenHeldBook();
        bool TakeBook(book::Document& out);
        bool BookOpen(uint64_t token) const;
        void CancelBook(uint64_t token);
        bool FinishBook(const book::Document& document, bool sign);
        bool RunBookCommand(uint64_t token, size_t page, size_t action);

        void TickServerGui();
        void ResetServerGui();
        virtual std::vector<BossBar> BossBars() const;
        std::shared_ptr<const ScoreboardView> ScoreboardSnapshot() const;
        ScoreboardView Scoreboard() const;
        TitleText GetTitleText() const;
        ScreenAnimation TakeScreenAnimation();
        bool TakeCreditsRequest();
        bool TakeToast(ServerToast& out);
        bool TakePickItemNotice(GuiDataState::Notice& out);
        std::optional<MapView> Map(int64_t id) const;
        virtual void RequestMapIfMissing(int64_t) {}
        int OwnPermission() const;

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
        std::vector<std::pair<uint32_t, uint32_t>> PacketCounts();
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
        void ReplaySelectSlot(int slot);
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
        virtual ScoreboardView ReadScoreboard() const = 0;
        ScoreboardView RankScores(const std::string& objective, session::ScoreTieBreak order) const;
        virtual void HandleInjected(uint32_t id, const std::vector<uint8_t>& body) = 0;
        virtual void DropFormsForWorldChange();

        void SetDisconnectInfo(int reason, const std::string& message, bool lost);
        void LoseConnection(std::string error);

        void RecordLocalActor(uint64_t id, bool removed, const entity::LocalActor& actor = {});

        void ResetLocalPlayer();
        void ResetActiveEffects();
        void ResetMovementProtocolState();
        void QueueTeleportAcknowledgment();
        proto::Vec3F HeadPos(const float fallback[3]) const;
        void QueueServerMotion(ServerMotion motion);
        void NoteHurt();
        void NoteKnockback(float vx, float vz);

        using CrackState = session::BlockChanges::CrackState;

        void QueueSignEditor(int x, int y, int z, bool front);
        void PushChat(const std::string& line);
        void PushRichChat(java::RichChat line);
        void PushSound(SoundRequest request);
        void PushParticle(ParticleEvent event);

        using ActiveEffect = session::LocalPlayerState::ActiveEffect;

        BlockPalette& blockPalette;
        BlockEntityStore blockEntities;
        CameraEffects cameraEffects;

        session::ServerUiState serverUi;
        session::EventInbox inbox;
        ModChannelQueue scriptMessages;
        session::LocalPlayerState playerState;
        session::Cooldowns cooldowns;
        session::WorldState worldState;
        session::LoadingProgress loadProgress;
        session::ConnectionState connectionState;
        const session::VersionRules* rules = &session::bedrockRules;

        std::atomic<State> state{State::Disconnected};
        session::PacketObservers observers;
        Level netLevel;
        bool blockNamesLearned = false;
        session::BlockChanges blockChanges;

        std::string playerName = "Perlin";
        LoadedSkin skin;
        entity::EntityTracker entities;
        struct OwnedLocalActor {
            std::string owner;
            entity::LocalActor actor;
        };
        std::map<uint64_t, OwnedLocalActor> localActors;
        std::shared_ptr<xbox::Account> account;
        session::MovementState motionState;
        session::NetworkStats networkStats;

        session::InventoryWindow inventoryWindow;
        bool useOffhand = false;
        bool attackOffhand = false;
        InventoryView inventory;
        CreativeCatalog creative;
    };

}
