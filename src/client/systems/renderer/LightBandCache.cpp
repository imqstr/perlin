#include "client/systems/renderer/LightBandCache.hpp"

#include "world/level/lighting/LightStore.hpp"
#include "util/ThreadPool.hpp"

namespace perlin {
    uint8_t LightBandCache::At(Level& level, int bx, int by, int bz, TimePoint now, ThreadPool* workers) {
        const uint64_t currentGeneration = registry.Generation();
        const uint64_t epoch = level.clearCounter.load(std::memory_order_relaxed);
        if (owner != &level || levelGeneration != epoch || lightGeneration != currentGeneration) {
            levelGeneration = epoch;
            budget = FrameBudget();
            lightGeneration = currentGeneration;
            pending.reset();
            bands.clear();
            insertionOrder.clear();
            owner = &level;
        }
        if (now != budgetFrame) {
            if (pending && pending->ready.load(std::memory_order_acquire)) {
                std::shared_lock lock(level.mutex, std::try_to_lock);
                if (lock.owns_lock()) {
                    auto found = bands.find(pending->key);
                    if (found != bands.end() && found->second.staleSince != TimePoint{} &&
                        level.clearCounter.load(std::memory_order_relaxed) == epoch &&
                        level.AreaVersionHeld(pending->cx, pending->cz) == pending->area) {
                        auto& dst = found->second;
                        dst.lit = std::move(pending->lit);
                        dst.at = now;
                        dst.area = pending->area;
                        dst.counter = level.changeCounter.load(std::memory_order_relaxed);
                        dst.staleSince = {};
                        dst.retryAfter = {};
                    }
                    pending.reset();
                }
            }
            // A pool shutdown can discard a queued job, and a failed computation never sets ready.
            if (pending && pending->finished.load() && !pending->ready.load(std::memory_order_acquire))
                pending.reset();
            budgetFrame = now;
            budget = FrameBudget();
        }
        const int cx = bx >> 4, cz = bz >> 4, band = by >> 4;
        const uint64_t key = (static_cast<uint64_t>(cx & 0xFFFFF) << 28) |
                             (static_cast<uint64_t>(cz & 0xFFFFF) << 8) |
                             static_cast<uint64_t>((band + 128) & 0xFF);
        auto it = bands.find(key);
        if (it == bands.end()) {
            if (budget <= 0)
                return 0xF0;
            // Recycle one band instead of destroying every lighting buffer
            // and forcing a cold cache when the player crosses the limit.
            if (bands.size() >= 2048) {
                auto node = bands.extract(insertionOrder.front());
                insertionOrder.pop_front();
                node.key() = key;
                node.mapped().at = {};
                node.mapped().counter = 0;
                node.mapped().area = 0;
                node.mapped().staleSince = {};
                node.mapped().retryAfter = {};
                it = bands.insert(std::move(node)).position;
            } else {
                it = bands.try_emplace(key).first;
            }
            insertionOrder.push_back(key);
        }
        Band& b = it->second;
        const auto age = now - b.at;
        const bool fresh = b.at == TimePoint{};
        const uint64_t counter = level.changeCounter.load(std::memory_order_relaxed);
        if (deferRelight && now < b.retryAfter)
            return fresh ? 0xF0 : b.lit.At(bx & 15, by, bz & 15);
        if (fresh && budget <= 0)
            return 0xF0;
        if (budget > 0 && (fresh || b.staleSince != TimePoint{} ||
                           (counter != b.counter && (unlimited || age > std::chrono::milliseconds(400))) ||
                           age > std::chrono::seconds(20))) {
            std::shared_lock lock(level.mutex, std::try_to_lock);
            if (!lock.owns_lock()) {
                --budget;
                return fresh ? 0xF0 : b.lit.At(bx & 15, by, bz & 15);
            }
            const uint64_t area = level.AreaVersionHeld(cx, cz);
            if (!fresh && area == b.area && b.staleSince == TimePoint{} && age <= std::chrono::seconds(20)) {
                b.counter = counter;
                b.at = now;
            } else {
                --budget;
                const bool defer = deferRelight && (workers || b.staleSince == TimePoint{} ||
                                                    now - b.staleSince < kMaxDeferred);
                const auto retry = [&] {
                    if (b.staleSince == TimePoint{})
                        b.staleSince = now;
                    b.retryAfter = now + std::chrono::milliseconds(50);
                    return fresh ? uint8_t{0xF0} : b.lit.At(bx & 15, by, bz & 15);
                };
                const auto refresh = [&] {
                    if (workers && !pending && b.staleSince != TimePoint{} &&
                        now - b.staleSince >= kMaxDeferred) {
                        auto snapshot = std::make_shared<Level>();
                        snapshot->chunks.reserve(9);
                        for (int z = cz - 1; z <= cz + 1; ++z)
                            for (int x = cx - 1; x <= cx + 1; ++x) {
                                const ChunkPos pos{x, z};
                                auto chunk = level.chunks.find(pos);
                                if (chunk != level.chunks.end())
                                    snapshot->chunks.emplace(pos, chunk->second.Clone());
                            }
                        lock.unlock();
                        auto job = std::make_shared<Refresh>();
                        job->cx = cx;
                        job->cz = cz;
                        job->key = key;
                        job->area = area;
                        std::shared_ptr<void> finishToken(nullptr, [job](void*) {
                            job->finished.store(true);
                        });
                        if (workers->TrySubmitImmediate(
                                [job, snapshot, band, token = std::move(finishToken)] {
                                    if (!ChunkLighting::Compute(*snapshot, {job->cx, job->cz}, band * 16 - 8,
                                                                band * 16 + 23, job->lit))
                                        return;
                                    job->ready.store(true, std::memory_order_release);
                                }))
                            pending = std::move(job);
                    }
                    return retry();
                };
                auto* store = defer ? LightStore::TryExisting(level) : &LightStore::For(level, registry);
                if (!store)
                    return refresh();
                std::unique_lock storeLock(store->storeMutex, std::try_to_lock);
                if (!storeLock.owns_lock())
                    return retry();
                if (defer) {
                    if (!store->ReadCurrentHeld(level, {cx, cz}, band * 16 - 8, band * 16 + 23, b.lit)) {
                        storeLock.unlock();
                        return refresh();
                    }
                } else {
                    if (deferRelight)
                        budget = 0; // At most one overdue fallback per frame.
                    store->ExtractHeld(level, {cx, cz}, band * 16 - 8, band * 16 + 23, b.lit);
                }
                b.at = now;
                b.counter = counter;
                b.area = area;
                b.staleSince = {};
                b.retryAfter = {};
            }
        }
        return b.lit.At(bx & 15, by, bz & 15);
    }
}
