#include "client/systems/multiplayer/bedrock/ChunkPipeline.hpp"

#include <algorithm>
#include <utility>

namespace perlin::bedrock {
    ChunkPipeline::ChunkPipeline(GameSession& owner) : game(owner) {}

    bool ChunkPipeline::TakeBatch(std::deque<ChunkPacket>& batch) {
        std::unique_lock lock(mutex);
        workerId = std::this_thread::get_id();
        busy = false;
        completionCv.notify_all();
        cv.wait(lock, [&] {
            return stop || !in.empty();
        });
        if (stop) {
            workerId = {};
            completionCv.notify_all();
            return false;
        }
        batch.swap(in);
        activeBytes = std::exchange(queuedBytes, 0);
        activeCount = batch.size();
        busy = true;
        return true;
    }

    bool ChunkPipeline::IsCurrent(const ChunkPacket& packet) {
        std::lock_guard lock(mutex);
        return !stop && packet.cancellation == cancellation;
    }

    void ChunkPipeline::Finish(ChunkPacket& packet) {
        {
            std::lock_guard lock(mutex);
            activeBytes -= packet.body.size();
            std::vector<uint8_t>().swap(packet.body);
            --activeCount;
            completed = std::max(completed, packet.sequence);
        }
        completionCv.notify_all();
    }

    void ChunkPipeline::WaitUntilIdle() {
        std::unique_lock lock(mutex);
        // Replay callers need a bounded wait even if decoding stalls.
        completionCv.wait_for(lock, std::chrono::seconds(2), [&] {
            return in.empty() && !busy;
        });
    }

    bool ChunkPipeline::Idle() {
        std::lock_guard lock(mutex);
        return in.empty() && !busy;
    }

    ChunkPipeline::BarrierResult ChunkPipeline::WaitForEarlierWork(const Level& level, uint64_t generation) {
        std::unique_lock lock(mutex);
        if (stop)
            return BarrierResult::Cancelled;
        // A sent-packet observer cannot synchronously read the unfinished world
        // dispatch that is calling it, or reorder an entire UI lifecycle safely.
        if (workerId == std::this_thread::get_id())
            return BarrierResult::Reentrant;
        if (!WaitFor(lock, submitted) || generation != level.IngestGeneration())
            return BarrierResult::Cancelled;
        return BarrierResult::Ready;
    }

    bool ChunkPipeline::WaitFor(std::unique_lock<std::mutex>& lock, uint64_t sequence,
                                std::optional<std::chrono::milliseconds> longest) {
        const uint64_t initialCancellation = cancellation;
        const auto done = [&] {
            return completed >= sequence || cancellation != initialCancellation || stop;
        };
        ++barrierWaiters;
        completionCv.notify_all();
        if (longest)
            completionCv.wait_for(lock, *longest, done);
        else
            completionCv.wait(lock, done);
        --barrierWaiters;
        return cancellation == initialCancellation && !stop;
    }

    void ChunkPipeline::SettleBlocksBesidePlayer(std::chrono::milliseconds longest) {
        std::unique_lock lock(mutex);
        if (completed < lastBesidePlayer && workerId != std::this_thread::get_id())
            WaitFor(lock, lastBesidePlayer, longest);
    }

    size_t ChunkPipeline::Waiting() {
        std::lock_guard lock(mutex);
        return in.size() + activeCount;
    }

    bool ChunkPipeline::Backpressured() {
        std::lock_guard lock(mutex);
#ifdef PERLIN_MOBILE
        constexpr size_t maxBytes = (sizeof(void*) == 4 ? 4u : 8u) << 20;
#else
        constexpr size_t maxBytes = 16u << 20;
#endif
        return queuedBytes + activeBytes >= maxBytes || in.size() + activeCount >= 512;
    }

    void ChunkPipeline::CancelQueuedWorkLocked() {
        in.clear();
        queuedBytes = 0;
        ++cancellation;
        completed = submitted;
    }

    void ChunkPipeline::CancelQueuedWork() {
        {
            std::lock_guard lock(mutex);
            CancelQueuedWorkLocked();
        }
        completionCv.notify_all();
    }

    bool ChunkPipeline::Rewind(Level& level, int64_t epoch) {
        // Enqueue must not observe the new generation before old packets are cancelled.
        std::lock_guard lock(mutex);
        if (!level.RewindTo(epoch))
            return false;
        CancelQueuedWorkLocked();
        return true;
    }

    void ChunkPipeline::ClearBlobWaits() {
        std::lock_guard lock(blobMutex);
        blobWaits.clear();
        blobWaiters.clear();
        cacheStalled = false;
    }

    ChunkPipeline::ColumnInfo& ChunkPipeline::AddColumn(ChunkPos position) {
        columnBounds.Include(position.x, position.z);
        return columns[position];
    }

    void ChunkPipeline::ClearRequests() {
        requestedSlots.clear();
        colPending.clear();
        retries.clear();
        inflight.clear();
        reqQueue.clear();
        reqQueueFar.clear();
    }

    void ChunkPipeline::ClearColumns() {
        ClearRequests();
        columns.clear();
        columnBounds = {};
        std::fill_n(lodScanCentre, 2, INT32_MIN);
    }

    const std::vector<uint8_t>& ChunkPipeline::SubChunkBody::Bytes() const {
        return borrowed ? *borrowed : owned;
    }
}
