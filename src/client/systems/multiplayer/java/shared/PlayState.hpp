#pragma once

#include <future>
#include "network/java/JavaConnection.hpp"
#include "network/java/JavaTextures.hpp"
#include "network/java/JavaTeams.hpp"
#include "network/java/JavaMovement.hpp"
#include "network/java/JavaPlayState.hpp"
#include "network/java/JavaWindows.hpp"
#include "network/java/1.12.2/Java1122Combat.hpp"
#include "network/java/1.12.2/Java1122Extras.hpp"
#include "client/systems/model/EntityTracker.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace perlin {
    class GameSession;
}

namespace perlin::java {
    struct PlayState {
        explicit PlayState(GameSession& game);
        java::Connection* Transport() const;
        bool Connect(const std::string& host, uint16_t port);
        void ResetPlayExtras(bool newConnection);
        void Update();

        void ClearSkinRequests();
        void ResetWorldExtras();
        void ResetMovementHistory();
        bool localAppearance = false;
        java::Connection::Authorize authorize;
        std::array<uint16_t, 4096> blocks{};
        std::array<bool, 4096> blocksKnown{};
        java::Inventory inventory;
        std::array<java::Slot, 46> creativeSnapshot{};
        // Recipe and advancement changes hold worldExtraMutex. Boss IDs use serverUi.mutex and cooldowns use statusMutex.
        std::set<uint32_t> recipes1122, highlightedRecipes1122;
        java::v1122::AdvancementState advancements1122;
        std::string advancementTab1122;
        bool recipeBookOpen1122 = false, recipeBookFilter1122 = false;
        std::optional<std::pair<int, uint32_t>> lastRecipe1122;
        std::map<std::string, int64_t> bossIds;
        int64_t bossSerial = 0;
        std::map<int, int> cooldowns1122;
        std::map<uint64_t, std::pair<std::string, std::string>> commandMinecarts;
        std::array<std::optional<java::Slot>, 110> slotViewCache;
        bool serverClosed = false;
        bool joined = false, skyLight = true;
        int wireDimension = 0;
        java::WorldBorder border;
        java::PluginState plugins;
        java::CombatEvent combat;
        std::map<std::string, int32_t> statistics;
        std::atomic<uint64_t> cameraEntity{0};
        std::map<uint64_t, std::chrono::steady_clock::time_point> lightning;
        // Firework attachment metadata, guarded by worldExtraMutex.
        std::set<uint64_t> attachedRockets;
        std::optional<std::string> completionPending;
        std::optional<std::pair<std::string, std::vector<std::string>>> completion;
        std::array<double, 3> position{};
        bool sentSprint = false, sentSneak = false;
        int sentHeldSlot = 0;
        int sentViewDistance = -1;
        bool invulnerable = false;
        std::atomic<int> sprintState{-1};
        java::MovementAttribute movementAttribute;
        java::v1122::AttackCooldown attackCooldown;
        std::optional<std::array<int, 3>> lookBlock;
        std::optional<java::Textures> ownTextures;
        struct SkinRequest {
            std::string uuid;
            java::Textures textures;
        };
        struct SkinJob {
            SkinRequest request;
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
        std::map<std::array<uint16_t, 7>, uint16_t> appearanceCache;

    private:
        void ResetConnection();
        GameSession& game;
    };
}
