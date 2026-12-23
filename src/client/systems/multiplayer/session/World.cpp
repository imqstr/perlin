#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Log.hpp"
#include "util/Env.hpp"
#include "util/SimClock.hpp"
#include "world/level/Dimension.hpp"
#include "client/systems/mods/ModManager.hpp"
#include <mutex>

namespace perlin {

    void GameSession::AdoptWorld(GameSession& source) {
        if (&source == this)
            return;

        source.WaitChunkWorkIdle();
        std::scoped_lock lock(chunkPipeline.commitMutex, source.chunkPipeline.commitMutex);
        chunkPipeline.CancelQueuedWork();
        source.chunkPipeline.CancelQueuedWork();

        netLevel.TakeFrom(source.netLevel);
        blockEntities.TakeFrom(source.blockEntities);
        chunkPipeline.ResetTracking();
        source.chunkPipeline.ResetTracking();
    }

    void GameSession::WaitChunkWorkIdle() {
        chunkPipeline.WaitUntilIdle();
    }

    bool GameSession::ChunkWorkIdle() {
        return chunkPipeline.Idle();
    }

    void GameSession::ReplayEpoch(int64_t epoch) {
        if (epoch == netLevel.Epoch())
            return;
        WaitChunkWorkIdle();
        std::lock_guard commitLock(chunkPipeline.commitMutex);
        netLevel.SetEpoch(epoch);
    }

    bool GameSession::ReplayCanRewind(int64_t epoch) const {
        return netLevel.CanRewindTo(epoch);
    }

    bool GameSession::ReplayRewindWorld(int64_t epoch) {
        WaitChunkWorkIdle();
        std::lock_guard lock(chunkPipeline.commitMutex);
        if (!chunkPipeline.Rewind(netLevel, epoch))
            return false;
        chunkPipeline.ResetTracking();
        chunkPipeline.completionCv.notify_all();
        return true;
    }

    void GameSession::DropFormsForWorldChange() {
        std::lock_guard lock(serverUi.mutex);
        serverUi.CloseFormsLocked();
        serverUi.openBook.reset();
        javaScreens.forms.clear();
        serverUi.signForms.clear();
        serverUi.pendingDdui.clear();
        serverUi.openDdui.clear();
        serverUi.dduiState.Clear();
    }

    void GameSession::ResetWorldForDimension() {
        ClearLocalActors();
        loadProgress.viewRadiusChunks = 0;
        std::lock_guard commitLock(chunkPipeline.commitMutex);
        DropFormsForWorldChange();
        chunkPipeline.CancelQueuedWork();
        if (!observers.worldRetained) {
            netLevel.Clear();
            blockEntities.Clear();
        }
        chunkPipeline.ResetTracking();
        chunkPipeline.ClearBlobWaits();
        {
            std::lock_guard lock(observers.blobMutex);
            observers.usedBlobs.clear();
        }

        std::lock_guard requestLock(loadProgress.reqMutex);
        loadProgress.seenColumns.clear();
        chunkPipeline.ClearColumns();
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

    bool GameSession::ColumnSettled(int cx, int cz) const {
        std::lock_guard<std::mutex> lk(loadProgress.reqMutex);
        if (gameEdition() == SessionEdition::Java)
            return netLevel.ColumnReady(cx, cz);
        if (!loadProgress.seenColumns.contains({cx, cz}))
            return false;
        return chunkPipeline.colPending.find({cx, cz}) == chunkPipeline.colPending.end();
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

    bool GameSession::TakeBlockNamesLearned() {
        return blockNamesLearned.exchange(false);
    }

    bool GameSession::ServerAuthoritativeBlockBreaking() const {
        return bedrockSession.serverAuthBreaking.load();
    }

    entity::EntityTracker& GameSession::Entities() {
        return entities;
    }

    void GameSession::SetChunkRadius(int radius) {
        loadProgress.chunkRadius = platform::kAndroidArm32
                                       ? std::clamp(radius, 2, platform::kAndroidArm32MaxRenderDistance)
                                       : radius;
    }

    void GameSession::RequestChunkRadiusNow() {
        if (gameEdition() == SessionEdition::Java) {
            // The Java tick sends C15 when the clamped view distance changes.
            loadProgress.grantedRadius = loadProgress.chunkRadius;
            return;
        }
        bedrockSession.RequestChunkRadius();
    }

    void GameSession::SetNearRadius(int radius) {
        chunkPipeline.nearRadius = radius;
    }

    int GameSession::NearRadius() const {
        return chunkPipeline.nearRadius;
    }

    void GameSession::SetMaxViewDistance(int radius) {
        loadProgress.maxViewDistance = radius;
    }

    void GameSession::NoteBrokenSupport(int x, int y, int z, std::vector<std::pair<int, uint16_t>> above) {
        std::lock_guard lock(blockChanges.supportMutex);
        blockChanges.brokenSupports.push_back({x, y, z, std::move(above), std::chrono::steady_clock::now()});
    }

    void GameSession::NoteTime(int64_t ticks) {
        std::lock_guard lock(worldState.timeMutex);
        worldState.timeTotal = ticks >= 0 ? ticks : ((ticks % kTicksPerDay) + kTicksPerDay) % kTicksPerDay;
        worldState.timeAt = SimClock::Now();
    }

    void GameSession::NoteClock(int64_t ticks, bool paused) {
        std::lock_guard lock(worldState.timeMutex);
        worldState.timeTotal = ticks;
        worldState.clockPaused = paused;
        worldState.timeAt = SimClock::Now();
    }

    void GameSession::SetEmbeddedPaused(bool paused) {
        std::lock_guard lock(worldState.timeMutex);
        if (worldState.embeddedPaused == paused)
            return;
        worldState.CommitElapsedTicks();
        worldState.embeddedPaused = paused;
    }

    void GameSession::SetDayCycle(bool running) {
        std::lock_guard lock(worldState.timeMutex);
        worldState.CommitElapsedTicks();
        worldState.dayCycleRunning = running;
    }

    void GameSession::ClearCrack(int x, int y, int z) {
        std::lock_guard lock(blockChanges.crackMutex);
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
        std::lock_guard lock(blockChanges.crackMutex);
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
