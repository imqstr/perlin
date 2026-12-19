#include "client/systems/multiplayer/GameSession.hpp"
#include "client/systems/multiplayer/bedrock/ChunkRingScan.hpp"
#include "util/Log.hpp"
#include "client/systems/multiplayer/SessionPolicy.hpp"
#include "world/level/chunk/ChunkCodec.hpp"
#include "world/level/block/BlockPalette.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <mutex>
#include <unordered_set>

namespace perlin {
    using proto::SubchunkRequestPacket;
    void bedrock::ChunkPipeline::QueueSubChunkRequests(int dim, int cx, int cz, int firstSubY, int count,
                                                       bool distant) {
        bool idle = false;
        {
            std::lock_guard<std::mutex> lk(game.loadProgress.reqMutex);
            for (int i = 0; i < count; i++) {
                auto key = std::make_tuple(dim, cx, firstSubY + i, cz);
                if (!requestedSlots.insert(key).second)
                    continue;
                colPending[{cx, cz}]++;
                retries.erase(key);
                (distant ? reqQueueFar : reqQueue).push(key);
            }
            idle = colPending.find({cx, cz}) == colPending.end();
        }
        if (idle)
            game.netLevel.MarkComplete(cx, cz);
    }

    void bedrock::ChunkPipeline::Reload() {
        std::lock_guard commitLock(commitMutex);
        loadOrder.Synchronize(game.netLevel.IngestGeneration());
        std::vector<std::pair<ChunkPos, bedrock::ChunkPipeline::ColumnInfo>> cols;
        {
            std::lock_guard<std::mutex> lk(game.loadProgress.reqMutex);
            for (const auto& [pos, info] : columns)
                cols.emplace_back(
                    pos, bedrock::ChunkPipeline::ColumnInfo{info.dim, info.firstSubY, info.slots, {}});
            ClearRequests();
        }
        for (const auto& [pos, info] : cols) {
            if (info.dim != game.worldState.dimensionId)
                continue;
            const bool distant =
                std::max(std::abs(pos.x - game.loadProgress.viewCenterChunk[0]),
                         std::abs(pos.z - game.loadProgress.viewCenterChunk[1])) > nearRadius;
            if (distant) {
                const int take = std::min(info.slots, 3);
                QueueSubChunkRequests(info.dim, pos.x, pos.z, info.firstSubY + info.slots - take, take, true);
            } else {
                QueueSubChunkRequests(info.dim, pos.x, pos.z, info.firstSubY, info.slots);
            }
        }
        game.netLevel.MarkAllDirty();
        Log("chunk", "reload requested for {} columns", cols.size());
    }

    void bedrock::ChunkPipeline::DropSlot(const std::tuple<int, int, int, int>& key,
                                          std::vector<std::pair<int, int>>& completed) {
        if (requestedSlots.erase(key) == 0)
            return;
        const std::pair<int, int> column{std::get<1>(key), std::get<3>(key)};
        const auto it = colPending.find(column);
        if (it != colPending.end() && --it->second <= 0) {
            colPending.erase(it);
            completed.push_back(column);
        }
    }

    void bedrock::ChunkPipeline::FinishColumns(const std::vector<std::pair<int, int>>& finished) {
        for (const auto& column : finished)
            game.netLevel.MarkComplete(column.first, column.second);
    }

    void bedrock::ChunkPipeline::CompleteRequest(const std::tuple<int, int, int, int>& key, bool retry) {
        std::vector<std::pair<int, int>> completed;
        {
            std::lock_guard<std::mutex> lk(game.loadProgress.reqMutex);
            inflight.erase(key);
            if (retry && requestedSlots.contains(key) &&
                ++retries[key] <= bedrock::ChunkPipeline::kMaxSubChunkRetries) {
                reqQueue.push(key);
                return;
            }
            retries.erase(key);
            DropSlot(key, completed);
        }
        FinishColumns(completed);
    }

    int bedrock::ChunkPipeline::PendingSubChunkRequests() const {
        std::lock_guard<std::mutex> lk(game.loadProgress.reqMutex);
        return static_cast<int>(reqQueue.size());
    }

    void bedrock::ChunkPipeline::FillUnstreamedColumns() {
        auto& loading = game.loadProgress;
        auto& world = game.worldState;

        const auto now = std::chrono::steady_clock::now();
        if (now - loading.lastFill < std::chrono::milliseconds(750))
            return;
        const auto lastColumn = loading.lastColumnMs.load();
        if (!lastColumn || static_cast<int64_t>(Level::NowMs()) - lastColumn < 1500)
            return;
        std::unique_lock commitLock(commitMutex, std::try_to_lock);
        if (!commitLock.owns_lock())
            return;
        loadOrder.Synchronize(game.netLevel.IngestGeneration());
        if (lastColumn != loading.lastColumnMs.load())
            return;
        loading.lastFill = now;
        const int cx = loading.viewCenterChunk[0], cz = loading.viewCenterChunk[1];
        int radius = loading.chunkRadius;
        if (const int granted = loading.grantedRadius.load(); granted > 0)
            radius = std::min(radius, granted);
        if (loading.viewRadiusChunks > 0)
            radius = std::min(radius, loading.viewRadiusChunks);
        const DimensionInfo& dim = ChunkCodec::Dimension(world.dimensionId);
        constexpr size_t kPerScan = 48;
        std::vector<ChunkPos> missing;
        missing.reserve(kPerScan);
        {
            std::lock_guard<std::mutex> lk(loading.reqMutex);
            VisitChunkRings(radius, [&](int dx, int dz) {
                if (!loading.seenColumns.contains({cx + dx, cz + dz}))
                    missing.push_back({cx + dx, cz + dz});
                return missing.size() < kPerScan;
            });
        }
        if (missing.empty())
            return;
        for (const ChunkPos& p : missing) {
            const bool distant = std::max(std::abs(p.x - cx), std::abs(p.z - cz)) > nearRadius;
            game.netLevel.EnsureChunk(p.x, p.z, true, distant);
            {
                std::lock_guard<std::mutex> lk(loading.reqMutex);
                loading.seenColumns.insert({p.x, p.z});
                ColumnInfo& c = columns[p];
                c.dim = world.dimensionId;
                c.firstSubY = dim.MinSubChunk();
                c.slots = dim.slots;
            }
            if (distant) {
                QueueSubChunkRequests(world.dimensionId, p.x, p.z, dim.MinSubChunk() + 6, 8, true);
            } else {
                QueueSubChunkRequests(world.dimensionId, p.x, p.z, dim.MinSubChunk(), dim.slots, false);
            }
        }
        loading.statFilled += missing.size();
        static int logged = 0;
        if (logged++ < 8)
            Log("chunk",
                "client-side generation: requesting {} columns the server did not stream ({} so far, radius "
                "{})",
                missing.size(), loading.statFilled, radius);
    }

    void bedrock::ChunkPipeline::UpdateColumnLod() {
        auto& loading = game.loadProgress;

        const int cx = loading.viewCenterChunk[0], cz = loading.viewCenterChunk[1];
        if (cx == lodScanCentre[0] && cz == lodScanCentre[1] && nearRadius == lodScanRadius)
            return;
        std::unique_lock commitLock(commitMutex, std::try_to_lock);
        if (!commitLock.owns_lock())
            return;
        loadOrder.Synchronize(game.netLevel.IngestGeneration());
        // Only server-requestable columns can change LOD. Snapshot keys,
        // leaving heavy biome payloads in place until a promotion is needed.
        std::vector<ChunkPos> candidates, demote;
        {
            std::unique_lock lk(loading.reqMutex, std::try_to_lock);
            if (!lk.owns_lock())
                return;
            candidates.reserve(columns.size());
            for (const auto& entry : columns)
                candidates.push_back(entry.first);
        }
        if (!candidates.empty()) {
            std::shared_lock lk(game.netLevel.mutex, std::try_to_lock);
            if (!lk.owns_lock())
                return;
            std::erase_if(candidates, [&](const ChunkPos& p) {
                const auto distance = std::max(std::abs(int64_t(p.x) - cx), std::abs(int64_t(p.z) - cz));
                if (distance > nearRadius && distance <= int64_t(nearRadius) + 3)
                    return true;
                const auto found = game.netLevel.chunks.find(p);
                const bool loaded = found != game.netLevel.chunks.end() && !found->second.lodOnly;
                if (loaded && distance > nearRadius)
                    demote.push_back(p);
                return loaded || distance > nearRadius;
            });
        }
        std::vector<std::pair<ChunkPos, ColumnInfo>> promote;
        if (!candidates.empty()) {
            std::unique_lock lk(loading.reqMutex, std::try_to_lock);
            if (!lk.owns_lock())
                return;
            promote.reserve(candidates.size());
            for (const ChunkPos& p : candidates)
                if (const auto found = columns.find(p); found != columns.end())
                    promote.emplace_back(p, found->second);
        }
        // A busy lock above must leave the scan eligible for the next frame.
        lodScanRadius = nearRadius;
        lodScanCentre[0] = cx;
        lodScanCentre[1] = cz;
        for (const ChunkPos& p : demote) {
            game.netLevel.RemoveChunk(p.x, p.z);
            game.blockEntities.RemoveChunk(p.x, p.z);
            game.NoteModChunk(false, p.x, p.z);
        }
        if (!demote.empty()) {
            std::lock_guard<std::mutex> lk(loading.reqMutex);
            const std::unordered_set<ChunkPos, ChunkPosHash> discarded(demote.begin(), demote.end());
            ForgetColumnRequestsIf([&](const ChunkPos& p) {
                return discarded.contains(p);
            });
        }
        for (const auto& [pos, info] : promote) {
            if (info.slots <= 0)
                continue;
            if (!game.netLevel.PromoteLodOnly(pos.x, pos.z)) {
                game.netLevel.EnsureChunk(pos.x, pos.z, true, false);
                std::lock_guard<std::mutex> lk(loading.reqMutex);
                loading.seenColumns.insert({pos.x, pos.z});
            }
            ApplyBiomeColumn(pos.x, pos.z, info.biomes.data(), info.biomes.size(),
                             ChunkCodec::Dimension(info.dim));
            QueueSubChunkRequests(info.dim, pos.x, pos.z, info.firstSubY, info.slots, false);
        }
    }

    void bedrock::ChunkPipeline::PumpRequests(int budget) {
        constexpr size_t kMaxBatch = 32;
        if (game.Cancelled() || game.connectionState.transferring || game.connectionState.transferRequested ||
            game.state != GameSession::State::InGame)
            return;
        const auto now = std::chrono::steady_clock::now();
        // Timeouts are measured in seconds. Avoid contending with chunk
        // publication on every frame. A zero budget explicitly pumps cleanup.
        if (!budget || now >= nextBlobSweep)
            RetryBlobWaits();
        if (cacheStalled)
            return;
        std::vector<std::pair<int, int>> completed;
        if (!budget || now >= nextRequestSweep) {
            std::unique_lock lk(game.loadProgress.reqMutex, std::try_to_lock);
            if (!lk.owns_lock())
                return;
            nextRequestSweep = now + std::chrono::milliseconds(100);
            for (auto it = inflight.begin(); it != inflight.end();) {
                if (now - it->second < std::chrono::seconds(5)) {
                    ++it;
                    continue;
                }
                auto key = it->first;
                it = inflight.erase(it);
                if (requestedSlots.contains(key) &&
                    ++retries[key] <= bedrock::ChunkPipeline::kMaxSubChunkRetries) {
                    reqQueue.push(key);
                } else {
                    retries.erase(key);
                    DropSlot(key, completed);
                }
            }
        }
        FinishColumns(completed);
        const auto deadline = now + std::chrono::microseconds(game.loadProgress.Initialized() ? 500 : 6000);
        for (int i = 0; i < budget && (i == 0 || std::chrono::steady_clock::now() < deadline); i++) {
            int dimension = 0, cx = 0, cz = 0, firstY = 0, count = 0;
            {
                std::unique_lock lk(game.loadProgress.reqMutex, std::try_to_lock);
                if (!lk.owns_lock())
                    break;
                const size_t allowance = session::SubChunkRequestAllowance(inflight.size(),
                                                                          game.loadProgress.Initialized());
                if (allowance == 0)
                    break;
                const bool farOk = game.netLevel.lodOnlyCount.load() < 1500;
                reqQueue.SetCenter(game.loadProgress.viewCenterChunk[0],
                                   game.loadProgress.viewCenterChunk[1]);
                reqQueueFar.SetCenter(game.loadProgress.viewCenterChunk[0],
                                      game.loadProgress.viewCenterChunk[1]);
                const auto discardStale = [&](bedrock::ChunkPipeline::NearestQueue& q) {
                    while (!q.empty() && !requestedSlots.contains(q.front()))
                        q.pop();
                };
                discardStale(reqQueue);
                discardStale(reqQueueFar);
                bedrock::ChunkPipeline::NearestQueue& queue = !reqQueue.empty() ? reqQueue : reqQueueFar;
                if (queue.empty() || (&queue == &reqQueueFar && !farOk))
                    break;
                auto key = queue.front();
                dimension = std::get<0>(key);
                cx = std::get<1>(key);
                firstY = std::get<2>(key);
                cz = std::get<3>(key);
                const int limit = static_cast<int>(std::min(kMaxBatch, allowance));
                while (!queue.empty() && count < limit) {
                    const auto k = queue.front();
                    if (std::get<0>(k) != dimension || std::get<1>(k) != cx || std::get<3>(k) != cz ||
                        std::get<2>(k) != int64_t(firstY) + count)
                        break;
                    queue.pop();
                    if (!requestedSlots.contains(k))
                        break;
                    inflight[k] = now;
                    ++count;
                }
            }
            if (count == 0)
                continue;
            SubchunkRequestPacket req;
            req.requests.reserve(static_cast<size_t>(count));
            req.dimension = dimension;
            req.origin = {cx, 0, cz};
            for (int i = 0; i < count; i++)
                req.requests.push_back({0, static_cast<int8_t>(firstY + i), 0});
            if (!game.Send(req)) {
                std::lock_guard lock(game.loadProgress.reqMutex);
                for (int j = 0; j < count; ++j) {
                    const auto key = std::make_tuple(dimension, cx, firstY + j, cz);
                    inflight.erase(key);
                    if (requestedSlots.contains(key))
                        reqQueue.push(key);
                }
                break;
            }
            game.loadProgress.statRequestsSent += count;
        }
        LogChunkStats();
    }

    void bedrock::ChunkPipeline::LogChunkStats() {
        auto& loading = game.loadProgress;

        auto now = std::chrono::steady_clock::now();
        if (now - loading.lastStatLog < std::chrono::seconds(3))
            return;
        size_t pending, distant, active;
        {
            std::unique_lock lock(loading.reqMutex, std::try_to_lock);
            if (!lock.owns_lock())
                return;
            pending = reqQueue.size();
            distant = reqQueueFar.size();
            active = inflight.size();
        }
        loading.lastStatLog = now;
        if (loading.statLevelChunks == 0 && loading.statRequestsSent == 0)
            return;
        Log("chunk",
            "stats: levelChunks={} requestsSent={} replies={} subChunksApplied={} failed={} "
            "results[0..6,other]={},{},{},{},{},{},{},{} queued={}+{} lodOnly={} inflight={} blocksKnown={} blobs hit={} miss={} wire={}KB",
            loading.statLevelChunks, loading.statRequestsSent, loading.statSubChunkReplies,
            loading.statSubChunksApplied.load(), loading.statSubChunksFailed, loading.statResult[0],
            loading.statResult[1], loading.statResult[2], loading.statResult[3], loading.statResult[4],
            loading.statResult[5], loading.statResult[6], loading.statResult[7], pending, distant,
            game.netLevel.lodOnlyCount.load(), active, game.blockPalette.Count(), statBlobHit.load(),
            statBlobMiss.load(), game.networkStats.rxWireBytes.load() / 1024);
    }

}
