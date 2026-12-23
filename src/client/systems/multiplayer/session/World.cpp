#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Log.hpp"
#include "util/Env.hpp"
#include "util/SimClock.hpp"
#include "world/level/Dimension.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "client/systems/mods/ModManager.hpp"
#include <mutex>
#include <utility>

namespace perlin {
    void GameSession::AdoptWorld(GameSession& source) {
        netLevel.TakeFrom(source.netLevel);
        blockEntities.TakeFrom(source.blockEntities);
    }

    void GameSession::ReplayEpoch(int64_t epoch) {
        netLevel.SetEpoch(epoch);
    }

    bool GameSession::ReplayRewindWorld(int64_t epoch) {
        return netLevel.RewindTo(epoch);
    }

    void GameSession::DropFormsForWorldChange() {
        serverUi.CloseForms();
        serverUi.openBook.reset();
        serverUi.signForms.clear();
        serverUi.pendingDdui.clear();
        serverUi.openDdui.clear();
        serverUi.dduiState.Clear();
    }

    bool GameSession::ReplayCanRewind(int64_t epoch) const {
        return netLevel.CanRewindTo(epoch);
    }

    void GameSession::NoteModChunk(bool loaded, int x, int z) const {
        auto& manager = mods::ModManager::Instance();
        const abi::Event event = loaded ? abi::Event::ChunkLoaded : abi::Event::ChunkUnloaded;
        if (!manager.Wants(event))
            return;
        abi::Writer payload;
        payload.write(abi::EventChunk{x, z, static_cast<abi::Dimension>(worldState.dimensionId.load())});
        manager.Queue(event, std::move(payload));
    }

    CameraEffects& GameSession::Camera() {
        return cameraEffects;
    }

    Level& GameSession::NetLevel() {
        return netLevel;
    }

    BlockEntityStore& GameSession::BlockEntities() {
        return blockEntities;
    }

    const BlockEntityStore& GameSession::BlockEntities() const {
        return blockEntities;
    }

    void GameSession::TickLids() {
        const auto& rules = Rules().shulkerLid;
        std::vector<physics::ShulkerLid> open;
        for (const auto& [cell, facing] : blockEntities.OpenLids()) {
            const auto [x, y, z] = cell;
            bool loaded = false;
            const uint16_t block = netLevel.GetBlock(x, y, z, loaded);
            if (loaded && block == 0) {
                blockEntities.ForgetLid(cell);
                continue;
            }
            const bool shulkerBox = IsShulkerBox(blockPalette.Registry().Name(block));
            const auto lid = blockEntities.TickLid(cell, shulkerBox ? rules.step : physics::kChestLidStep);
            if (shulkerBox && !lid.closed())
                open.push_back(
                    physics::OpenShulkerLid(cell, blockPalette.ShulkerBoxFace(block, facing), lid, rules));
        }
        netLevel.SetShulkerLids(std::move(open));
    }

    bool GameSession::TakeBlockNamesLearned() {
        return std::exchange(blockNamesLearned, false);
    }

    entity::EntityTracker& GameSession::Entities() {
        return entities;
    }

    void GameSession::SetChunkRadius(int radius) {
        loadProgress.chunkRadius = platform::kAndroidArm32
                                       ? std::clamp(radius, 2, platform::kAndroidArm32MaxRenderDistance)
                                       : radius;
    }

    void GameSession::SetMaxViewDistance(int radius) {
        loadProgress.maxViewDistance = radius;
    }

    void GameSession::NoteTime(int64_t ticks) {
        worldState.timeTotal = ticks >= 0 ? ticks : ((ticks % kTicksPerDay) + kTicksPerDay) % kTicksPerDay;
        worldState.timeAt = SimClock::Now();
    }

    void GameSession::NoteClock(int64_t ticks, bool paused) {
        worldState.timeTotal = ticks;
        worldState.clockPaused = paused;
        worldState.timeAt = SimClock::Now();
    }

    void GameSession::SetEmbeddedPaused(bool paused) {
        if (worldState.embeddedPaused == paused)
            return;
        worldState.CommitElapsedTicks();
        worldState.embeddedPaused = paused;
    }

    void GameSession::SetDayCycle(bool running) {
        worldState.CommitElapsedTicks();
        worldState.dayCycleRunning = running;
    }

    void GameSession::ClearCrack(int x, int y, int z) {
        std::erase_if(blockChanges.crackStates, [&](const CrackState& c) {
            return c.x == x && c.y == y && c.z == z;
        });
        blockChanges.lastClearedCrack[0] = x;
        blockChanges.lastClearedCrack[1] = y;
        blockChanges.lastClearedCrack[2] = z;
        blockChanges.lastClearedAt = std::chrono::steady_clock::now();
    }

    std::vector<GameSession::BlockCrack> GameSession::Cracks() {
        constexpr double kJavaTimeoutSeconds = 20.0;
        constexpr double kBedrockTimeoutSeconds = 15.0;
        constexpr double kExpiredProgress = 1.25;
        constexpr int kCrackStages = 10;
        const auto now = std::chrono::steady_clock::now();
        std::vector<BlockCrack> out;
        for (auto it = blockChanges.crackStates.begin(); it != blockChanges.crackStates.end();) {
            const double ageSeconds = std::chrono::duration<double>(now - it->since).count();
            if (ageSeconds > (it->javaBreaker ? kJavaTimeoutSeconds : kBedrockTimeoutSeconds)) {
                it = blockChanges.crackStates.erase(it);
                continue;
            }
            if (it->javaBreaker) {
                out.push_back({it->x, it->y, it->z, it->javaStage});
                ++it;
                continue;
            }
            bool loaded = false;
            const auto current = netLevel.GetBlock(it->x, it->y, it->z, loaded);
            if (!loaded || current != it->targetBlock) {
                it = blockChanges.crackStates.erase(it);
                continue;
            }
            const double raw = it->progress + it->perSecond * ageSeconds;
            if (raw > kExpiredProgress) {
                it = blockChanges.crackStates.erase(it);
                continue;
            }
            const double progress = std::clamp(raw, 0.0, 1.0);
            out.push_back(
                {it->x, it->y, it->z, std::min(kCrackStages - 1, static_cast<int>(progress * kCrackStages))});
            ++it;
        }
        return out;
    }
}
