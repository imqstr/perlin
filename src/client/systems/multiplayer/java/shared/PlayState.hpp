#pragma once

#include <future>
#include <unordered_map>
#include "client/systems/multiplayer/MoveInput.hpp"
#include "client/systems/multiplayer/session/Views.hpp"
#include "network/java/1.20.1/Java1201.hpp"
#include "network/java/1.20.1/Java1201Chat.hpp"
#include "network/java/1.20.1/Java1201Pack.hpp"
#include "network/java/1.20.1/Java1201Play.hpp"
#include "network/java/JavaConnection.hpp"
#include "network/java/JavaTextures.hpp"
#include "network/java/JavaTeams.hpp"
#include "network/java/JavaEntityPresence.hpp"
#include "network/java/JavaLegacyBlocks.hpp"
#include "network/java/JavaMovement.hpp"
#include "network/java/JavaPlayState.hpp"
#include "network/java/JavaWindows.hpp"
#include "network/java/JavaAttackCooldown.hpp"
#include "network/java/1.12.2/Java1122Extras.hpp"
#include "client/systems/actor/EntityTracker.hpp"

#include <array>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace perlin::java {
    class GameSession;

    struct VersionActions;

    struct PlayState {
        explicit PlayState(GameSession& game);
        java::Connection* Transport() const;
        bool Connect(const std::string& host, uint16_t port);
        void OpenReplay(const std::string& name, const std::string& uuid, Connection::Sink sink = {});
        void ResetPlayExtras(bool newConnection);
        void Update();

        void ClearSkinRequests();
        void ResetWorldExtras();
        void ResetMovementHistory();
        const VersionActions* actions = nullptr;
        std::string profileId;
        java::v763::Dimensions dimensions;
        java::v763::ChatTypes chatTypes;
        std::unordered_map<std::string, uint8_t> localBiomes;
        std::vector<uint8_t> biomeIds;
        java::v763::Dimension dimension;
        std::string worldKey;
        std::vector<std::optional<std::pair<uint16_t, uint16_t>>> modernBlocks;
        java::v763::BlockPredictions predictions;
        movement::MoveInput::JavaCollisionPose collisionPose;
        java::v763::ChatHistory chatHistory;
        java::v763::ChatSigner chatSigner;
        java::v763::PlayState state1201;
        std::shared_ptr<const java::v763::AdvancementTree> advancementTree;
        java::v763::TrimRegistry trims;
        std::unordered_map<uint32_t, std::vector<uint32_t>> passengers;
        float eyeHeight = 1.62f;
        std::vector<perlin::session::ItemStackInfo> recipeOutputs;
        struct JavaChatPeer {
            java::v763::Uuid session{};
            java::Bytes publicKey;
            int64_t expires = 0;
            int64_t lastIndex = -1;
        };
        std::map<java::v763::Uuid, JavaChatPeer> chatPeers;
        bool secureChat = false;
        uint32_t sequence = 0;
        uint32_t menuState = 0, playerState = 0;
        std::array<std::vector<java::Slot>, 12> creativeTabs;
        uint32_t completionId = 0;

        bool localAppearance = false;
        java::Connection::Authorize authorize;
        std::array<uint16_t, 4096> blocks{};
        std::array<bool, 4096> blocksKnown{};
        java::Inventory inventory;
        std::array<java::Slot, 46> creativeSnapshot{};
        java::v1122::AdvancementState advancements1122;
        std::map<std::string, int64_t> bossIds;
        int64_t bossSerial = 0;
        std::map<uint64_t, std::pair<std::string, std::string>> commandMinecarts;
        std::array<std::optional<java::Slot>, 110> slotViewCache;
        bool serverClosed = false;
        bool joined = false, skyLight = true;
        int wireDimension = 0;
        java::WorldBorder border;
        java::PluginState plugins;
        java::CombatEvent combat;
        std::map<std::string, int32_t> statistics;
        uint64_t cameraEntity = 0;
        std::map<uint64_t, std::chrono::steady_clock::time_point> lightning;
        // Firework attachment metadata.
        std::set<uint64_t> attachedRockets;
        std::optional<std::string> completionPending;
        std::optional<std::pair<std::string, std::vector<std::string>>> completion;
        std::array<double, 3> position{};
        bool sentSprint = false, sentSneak = false;
        int sentHeldSlot = 0;
        int sentViewDistance = -1;
        bool invulnerable = false;
        std::optional<bool> sprintState;
        // EntityPlayer.itemInUse (Slot::object), or zero.
        uint64_t itemInUse = 0;
        // 1.8.9 ticks the new player between S07 and the first S08, behind GuiDownloadTerrain
        // when the dimension changed.
        bool awaitingSpawn = false, terrainScreen = false;
        // GuiDownloadTerrain closed since the last tick (Minecraft.setIngameFocus blocks clicks).
        bool terrainClosed = false;
        java::EntityPresence presence;
        java::MovementAttribute movementAttribute;
        java::AttackCooldown attackCooldown;
        std::optional<std::array<int, 3>> lookBlock;
        std::optional<java::Textures> ownTextures;
        struct SkinRequest {
            std::string uuid;
            java::Textures textures;
        };
        struct SkinJob {
            Textures textures;
            std::future<std::shared_ptr<const entity::SkinData>> skinReady;
            std::shared_ptr<const entity::SkinData> preview;
            std::future<std::shared_ptr<const entity::SkinData>> result;
        };
        std::deque<SkinRequest> skinQueue;
        std::vector<SkinJob> skinJobs;
        std::map<std::string, java::Textures> skinRequests;
        std::map<std::string, std::shared_ptr<const entity::SkinData>> skinCache;
        std::map<std::string, int64_t> scoreIds;
        java::TeamBook teams;
        std::chrono::steady_clock::time_point teamWarningAt{};
        std::array<std::string, 19> displayObjectives{};
        std::unordered_map<java::AppearanceKey, uint16_t, java::AppearanceKeyHash> appearanceCache;

    private:
        void PrepareProtocol(java::Version version);
        void ResetConnection();
        GameSession& game;
    };
}
