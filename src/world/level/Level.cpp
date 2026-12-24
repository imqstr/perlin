#include <utility>
#include <mutex>
#include <shared_mutex>
#include <condition_variable>
#include <thread>
#include "world/level/Level.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <iterator>

namespace perlin {
    void Level::EnableUndo(size_t capBytes) {
        std::lock_guard lock(mutex);
        undoOn = capBytes > 0;
        undoCap = capBytes;
        undo.clear();
        loggedEpoch.clear();
        undoBytes = 0;
        undoFloor = currentEpoch.load();
    }

    void Level::LogBefore(const ChunkPos& pos) {
        if (!undoOn)
            return;
        const int64_t epoch = currentEpoch.load();
        auto [slot, fresh] = loggedEpoch.try_emplace(pos, epoch);
        if (!fresh) {
            if (slot->second == epoch)
                return;
            slot->second = epoch;
        }
        UndoEntry entry;
        entry.epoch = epoch;
        entry.pos = pos;
        const auto it = chunks.find(pos);
        entry.existed = it != chunks.end();
        if (entry.existed) {
            entry.data = it->second.Clone();
            entry.bytes = entry.data.ApproxBytes();
        } else {
            entry.bytes = sizeof(UndoEntry);
        }
        undoBytes += entry.bytes;
        undo.push_back(std::move(entry));
        while (undoBytes > undoCap && undo.size() > 1) {
            const int64_t oldest = undo.front().epoch;
            while (!undo.empty() && undo.front().epoch == oldest) {
                undoBytes -= std::min(undoBytes, undo.front().bytes);
                undo.pop_front();
            }
            undoFloor = oldest + 1;
        }
    }

    bool Level::CanRewindTo(int64_t epoch) const {
        std::shared_lock lock(mutex);
        return undoOn && epoch >= undoFloor;
    }

    bool Level::RewindTo(int64_t epoch) {
        std::lock_guard lock(mutex);
        if (!undoOn || epoch < undoFloor)
            return false;
        ingestGeneration.fetch_add(1, std::memory_order_release);
        while (!undo.empty() && undo.back().epoch >= epoch) {
            UndoEntry& e = undo.back();
            const auto cur = chunks.find(e.pos);
            if (e.existed) {
                uint64_t version = e.data.version, border = e.data.borderVersion;
                uint64_t borderLight = e.data.borderLightVersion;
                if (cur != chunks.end()) {
                    version = std::max(version, cur->second.version);
                    border = std::max(border, cur->second.borderVersion);
                    borderLight = std::max(borderLight, cur->second.borderLightVersion);
                    if (cur->second.lodOnly)
                        lodOnlyCount--;
                    chunks.erase(cur);
                }
                auto [it, inserted] = chunks.emplace(e.pos, std::move(e.data));
                (void)inserted;
                loadedBounds.Include(e.pos.x, e.pos.z);
                it->second.version = version + 1;
                it->second.borderVersion = border + 1;
                it->second.borderLightVersion = borderLight;
                it->second.queued = false;
                if (it->second.lodOnly)
                    lodOnlyCount++;
                Touch(it->first, it->second);
            }
            undoBytes -= std::min(undoBytes, e.bytes);
            undo.pop_back();
        }
        loggedEpoch.clear();
        changeCounter++;
        currentEpoch.store(epoch);
        return true;
    }

    void Level::TakeFrom(Level& other) {
        if (&other == this)
            return;
        std::scoped_lock lock(mutex, other.mutex);
        ingestGeneration.fetch_add(1, std::memory_order_release);
        other.ingestGeneration.fetch_add(1, std::memory_order_release);
        chunks = std::move(other.chunks);
        sharedSections = std::exchange(other.sharedSections, {});
        sharedJava = std::exchange(other.sharedJava, {});
        biomeWeather = std::move(other.biomeWeather);
        other.biomeWeather = {};
        ++biomeWeatherRevision;
        ++other.biomeWeatherRevision;
        activePistons = std::move(other.activePistons);
        javaProtocol.store(other.javaProtocol.exchange(0), std::memory_order_release);
        javaStateEnabled.store(other.javaStateEnabled.load(std::memory_order_relaxed),
                               std::memory_order_release);
        loadedBounds = other.loadedBounds;
        other.chunks.clear();
        other.javaStateEnabled.store(false, std::memory_order_release);
        other.loadedBounds = {};
        lightCache.reset();
        other.lightCache.reset();
        // Columns that a rewind just restored are still waiting here to be drawn again.
        dirty = std::move(other.dirty);
        other.dirty.clear();
        undo = std::move(other.undo);
        other.undo.clear();
        loggedEpoch = std::move(other.loggedEpoch);
        other.loggedEpoch.clear();
        undoBytes = other.undoBytes;
        other.undoBytes = 0;
        undoCap = other.undoCap;
        undoOn = other.undoOn;
        undoFloor = other.undoFloor;
        currentEpoch.store(other.currentEpoch.load());
        lodOnlyCount = other.lodOnlyCount.load();
        other.lodOnlyCount = 0;
        changeCounter++;
    }

    std::vector<Level::SnapshotCell> Level::SnapshotRegion(int x, int y, int z, uint32_t w, uint32_t h,
                                                           uint32_t d) const {
        if (!w || !h || !d || w > 4096 || h > 4096 || d > 4096 || uint64_t(w) * h * d > 4096 ||
            x < -30000000 || x > 30000000 - int(w) || z < -30000000 || z > 30000000 - int(d) ||
            y < Chunk::MIN_Y || y > Chunk::MIN_Y + Chunk::HEIGHT - int(h))
            return {};
        std::vector<SnapshotCell> out;
        out.reserve(size_t(w) * h * d);
        std::shared_lock lock(mutex);
        for (uint32_t dy = 0; dy < h; ++dy)
            for (uint32_t dz = 0; dz < d; ++dz)
                for (uint32_t dx = 0; dx < w; ++dx) {
                    const int wx = x + int(dx), wy = y + int(dy), wz = z + int(dz);
                    const auto it = chunks.find({wx >> 4, wz >> 4});
                    if (it == chunks.end()) {
                        out.push_back({});
                        continue;
                    }
                    const auto& c = it->second;
                    out.push_back({c.Get(wx & 15, wy, wz & 15), c.GetLiquid(wx & 15, wy, wz & 15),
                                   c.GetBiome(wx & 15, wy, wz & 15), true});
                }
        return out;
    }

    uint16_t Level::GetBlock(int x, int y, int z) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        return it == chunks.end() ? 0 : it->second.Get(x & 15, y, z & 15);
    }

    uint16_t Level::GetBlock(int x, int y, int z, bool& loaded) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        loaded = it != chunks.end();
        return loaded ? it->second.Get(x & 15, y, z & 15) : 0;
    }

    uint16_t Level::GetLiquid(int x, int y, int z) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        return it == chunks.end() ? 0 : it->second.GetLiquid(x & 15, y, z & 15);
    }

    void Level::SetLiquid(int x, int y, int z, uint16_t id) {
        std::lock_guard lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end())
            return;
        if (it->second.GetLiquid(x & 15, y, z & 15) == id)
            return;
        LogBefore(it->first);
        changeCounter++;
        it->second.SetLiquid(x & 15, y, z & 15, id);
        it->second.version++;
        if ((x & 15) == 0 || (x & 15) == 15 || (z & 15) == 0 || (z & 15) == 15)
            it->second.borderVersion++;
        Touch(it->first, it->second);
    }

    uint8_t Level::GetBiome(int x, int y, int z) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        return it == chunks.end() ? kDefaultBiome : it->second.GetBiome(x & 15, y, z & 15);
    }

    std::array<uint8_t, 25> Level::BiomeNeighborhood(int x, int y, int z) const {
        std::array<uint8_t, 25> result;
        std::shared_lock lock(mutex);
        size_t i = 0;
        for (int dz = -2; dz <= 2; ++dz) {
            const int bz = z + dz;
            for (int dx = -2; dx <= 2;) {
                const int bx = x + dx;
                const auto it = chunks.find({bx >> 4, bz >> 4});
                const int count = std::min(3 - dx, 16 - (bx & 15));
                for (int n = 0; n < count; ++n)
                    result[i++] =
                        it == chunks.end() ? kDefaultBiome : it->second.GetBiome((bx & 15) + n, y, bz & 15);
                dx += count;
            }
        }
        return result;
    }

    uint8_t Level::GetBiomeWithWeather(int x, int y, int z, std::optional<BiomeWeather>& climate) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        const uint8_t id = it == chunks.end() ? kDefaultBiome : it->second.GetBiome(x & 15, y, z & 15);
        climate = biomeWeather[id];
        return id;
    }

    int Level::FindBlockBelow(int x, int z, int fromY, const std::function<bool(uint16_t)>& accept) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end())
            return Chunk::MIN_Y - 1;
        const Chunk& chunk = it->second;
        const int top = std::min(fromY, Chunk::MIN_Y + Chunk::HEIGHT - 1);
        for (int y = top; y >= Chunk::MIN_Y; y--)
            if (accept(chunk.Get(x & 15, y, z & 15)))
                return y;
        return Chunk::MIN_Y - 1;
    }

    int Level::FindBlockBelowPure(int x, int z, int fromY,
                                  const std::function<bool(uint16_t)>& accept) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end())
            return Chunk::MIN_Y - 1;
        return it->second.FindBlockBelowPure(x & 15, z & 15, fromY, accept);
    }

    void Level::SetBlock(int x, int y, int z, uint16_t id) {
        std::lock_guard lock(mutex);
        SetBlockLocked(x, y, z, id, std::nullopt);
    }

    uint16_t JavaChunkStates::Get(int x, int y, int z) const {
        if ((y >> 4) < bottom || (y >> 4) >= bottom + 24)
            return 0;
        const auto& section = sections[(y >> 4) - bottom];
        return section ? (*section)[((y & 15) * 16 + (z & 15)) * 16 + (x & 15)] : 0;
    }

    uint16_t JavaChunkStates::WireState(int x, int y, int z) const {
        const int index = (y >> 4) - bottom;
        if (index < 0 || index >= static_cast<int>(wireSections.size()) || !wireSections[index])
            return UINT16_MAX;

        return (*wireSections[index])[((y & 15) * 16 + (z & 15)) * 16 + (x & 15)];
    }

    const JavaPiston* JavaChunkStates::PistonAt(int x, int y, int z) const {
        for (const auto& piston : pistons) {
            if (piston.block.position == physics::java1201::PistonCell{x, y, z})
                return &piston;
        }

        return nullptr;
    }

    std::vector<physics::java1201::MovingBlock> Level::AdvanceJavaPistons() {
        std::vector<physics::java1201::MovingBlock> moving;
        std::lock_guard lock(mutex);
        size_t count = 0;
        for (const auto position : activePistons) {
            const auto [x, y, z] = position;
            const auto column = chunks.find({x >> 4, z >> 4});
            if (column == chunks.end() || !column->second.javaStates)
                continue;

            auto& current = column->second.javaStates;
            const auto* piston = current->PistonAt(x, y, z);
            if (!piston)
                continue;

            // The client keeps the tile for five more ticks at full progress.
            if (piston->block.tick >= 7) {
                SetBlockLocked(x, y, z, piston->finalId, piston->finalRaw, piston->block.state);
                continue;
            }

            if (piston->block.tick < 2)
                moving.push_back(piston->block);

            LogBefore(column->first);
            auto next = std::make_shared<JavaChunkStates>(*current);
            const auto index = piston - current->pistons.data();
            ++next->pistons[index].block.tick;
            current = std::move(next);
            activePistons[count++] = position;
        }

        activePistons.resize(count);
        return moving;
    }

    void Level::SetJavaBlock(int x, int y, int z, uint16_t id, uint16_t raw, uint16_t wireState,
                             const JavaPiston* piston) {
        if (y < Chunk::MIN_Y || y >= Chunk::MIN_Y + Chunk::HEIGHT)
            return;
        std::lock_guard lock(mutex);
        if (y < 0 || y >= 256) {
            auto it = chunks.find({x >> 4, z >> 4});
            if (it == chunks.end() || !it->second.javaStates || it->second.javaStates->bottom != -4)
                return;
        }
        SetBlockLocked(x, y, z, id, raw, wireState, piston);
    }

    void Level::SetJavaAppearance(int x, int y, int z, uint16_t id) {
        if (y < 0 || y >= 256)
            return;
        std::lock_guard lock(mutex);
        auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end() || !it->second.javaStates || it->second.Get(x & 15, y, z & 15) == id)
            return;
        LogBefore(it->first);
        ++changeCounter;
        it->second.Set(x & 15, y, z & 15, id);
        ++it->second.version;
        if ((x & 15) == 0 || (x & 15) == 15 || (z & 15) == 0 || (z & 15) == 15)
            ++it->second.borderVersion;
        Touch(it->first, it->second);
    }

    std::shared_ptr<const JavaChunkStates> Level::JavaStatesSnapshot(int cx, int cz) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({cx, cz});
        return it == chunks.end() ? nullptr : it->second.javaStates;
    }

    std::optional<uint16_t> Level::GetJavaBlock(int x, int y, int z) const {
        if (!HasJavaStates())
            return std::nullopt;
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end() || !it->second.javaStates)
            return std::nullopt;
        return it->second.javaStates->Get(x, y, z);
    }

    std::optional<int> Level::GetJavaLight(int x, int y, int z) const {
        if (y < -64 || y > 319)
            return std::nullopt;
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end() || !it->second.javaLight)
            return std::nullopt;
        auto index = (y >> 4) - it->second.javaLight->bottom;
        if (index < 0 || index >= 24 || (!it->second.javaLight->authoritative && y > 255))
            return std::nullopt;
        const auto& section = it->second.javaLight->sections[index];
        if (!section)
            return it->second.javaLight->sky ? 15 : 0;
        const uint8_t v = (*section)[static_cast<size_t>(((y & 15) * 16 + (z & 15)) * 16 + (x & 15))];
        return std::max(v & 15, it->second.javaLight->sky ? v >> 4 : 0);
    }

    void Level::SetJavaStates(int cx, int cz, JavaChunkStates states, uint16_t mask, bool full) {
        std::lock_guard lock(mutex);
        const auto it = chunks.find({cx, cz});
        if (it == chunks.end())
            return;
        if (!full && it->second.javaStates)
            for (int i = 0; i < 16; i++)
                if (!(mask & (1u << i))) {
                    states.sections[i] = it->second.javaStates->sections[i];
                    states.wireSections[i] = it->second.javaStates->wireSections[i];
                }
        LogBefore(it->first);
        it->second.javaStates = std::make_shared<const JavaChunkStates>(std::move(states));
        javaStateEnabled.store(true, std::memory_order_release);
    }

    void Level::SetBlockLocked(int x, int y, int z, uint16_t id, std::optional<uint16_t> raw,
                               uint16_t wireState, const JavaPiston* piston) {
        const auto it = chunks.find({x >> 4, z >> 4});
        if (it == chunks.end())
            return;
        const auto& previous = it->second.javaStates;
        if (raw && !piston && previous && previous->WireState(x, y, z) == wireState &&
            previous->PistonAt(x, y, z))
            return;

        if (raw && (piston || !previous || previous->Get(x, y, z) != *raw ||
                    previous->WireState(x, y, z) != wireState)) {
            LogBefore(it->first);
            auto states = it->second.javaStates ? std::make_shared<JavaChunkStates>(*it->second.javaStates)
                                                : std::make_shared<JavaChunkStates>();
            const int index = (y >> 4) - states->bottom;
            if (index < 0 || index >= static_cast<int>(states->sections.size()))
                return;

            const int cell = ((y & 15) * 16 + (z & 15)) * 16 + (x & 15);
            auto& old = states->sections[index];
            if (!old || (*old)[cell] != *raw) {
                auto section = old ? std::make_shared<JavaChunkStates::Section>(*old)
                                   : std::make_shared<JavaChunkStates::Section>();
                (*section)[cell] = *raw;
                old = std::move(section);
            }

            auto& wire = states->wireSections[index];
            if ((wire && (*wire)[cell] != wireState) || (!wire && wireState != UINT16_MAX)) {
                auto section = std::make_shared<JavaChunkStates::Section>();
                if (wire)
                    *section = *wire;
                else
                    section->fill(UINT16_MAX);

                (*section)[cell] = wireState;
                wire = std::move(section);
            }

            const physics::java1201::PistonCell position{x, y, z};
            std::erase_if(states->pistons, [&](const JavaPiston& active) {
                return active.block.position == position;
            });

            if (piston) {
                states->pistons.push_back(*piston);
                if (std::ranges::find(activePistons, position) == activePistons.end())
                    activePistons.push_back(position);
            }

            it->second.javaStates = std::move(states);
            javaStateEnabled.store(true, std::memory_order_release);
        }
        if (it->second.Get(x & 15, y, z & 15) == id)
            return;
        LogBefore(it->first);
        changeCounter++;
        it->second.Set(x & 15, y, z & 15, id);
        if (it->second.javaLight && !it->second.javaLight->authoritative) {
            // Block changes do not include light arrays in protocol 47. Recompute locally until refreshed.
            for (int dz = -1; dz <= 1; dz++)
                for (int dx = -1; dx <= 1; dx++) {
                    auto other = chunks.find({(x >> 4) + dx, (z >> 4) + dz});
                    if (other == chunks.end() || !other->second.javaLight)
                        continue;
                    if (std::ranges::none_of(other->second.javaLight->sections, [](const auto& section) {
                            return bool(section);
                        }))
                        continue;
                    LogBefore(other->first);
                    auto replacement = std::make_shared<JavaChunkLight>();
                    replacement->sky = other->second.javaLight->sky;
                    other->second.javaLight = std::move(replacement);
                    ++other->second.version;
                    ++other->second.borderVersion;
                    Touch(other->first, other->second);
                }
        }
        it->second.version++;
        if ((x & 15) == 0 || (x & 15) == 15 || (z & 15) == 0 || (z & 15) == 15)
            it->second.borderVersion++;
        Touch(it->first, it->second);
    }

    void Level::CollectOutsideChunks(int cx, int cz, int radius, std::vector<ChunkPos>& out) const {
        std::lock_guard lock(mutex);
        if (loadedBounds.Within(cx, cz, radius))
            return;
        // Refresh from actual membership, including columns the caller will
        // remove afterwards. Until the next scan these bounds may be larger
        // than needed, but never smaller than the live map.
        loadedBounds = {};
        for (const auto& [pos, chunk] : chunks) {
            loadedBounds.Include(pos.x, pos.z);
            if (ChunkBounds::Outside(pos.x, pos.z, cx, cz, radius))
                out.push_back(pos);
        }
    }

    bool Level::RemoveChunk(int cx, int cz) {
        return RemoveChunkIf(cx, cz, 0);
    }

    namespace {
        // Freeing a column (24 sections of block, liquid and biome storage) is pure
        // memory work. Unloading a strip of a hundred columns at once while the
        // player moves made a visible frame spike and held the level lock for its
        // duration, so unloaded columns are freed on a background thread. So is a
        // whole world with its light.
        using ChunkMap = decltype(Level::chunks);
        struct Leftovers {
            ChunkMap::node_type column;
            std::unique_ptr<ChunkMap> world;
            std::shared_ptr<void> light;
        };
        class ChunkRetirer {
        public:
            void Retire(Leftovers&& old) {
#if defined(__EMSCRIPTEN__) && !defined(__EMSCRIPTEN_PTHREADS__)
                old = {};
                return;
#endif
                {
                    std::lock_guard lock(mutex);
                    queue.push_back(std::move(old));
                    if (!worker.joinable())
                        worker = std::thread([this] {
                            Run();
                        });
                }
                wake.notify_one();
            }
            ~ChunkRetirer() {
                {
                    std::lock_guard lock(mutex);
                    stop = true;
                }
                wake.notify_one();
                if (worker.joinable())
                    worker.join();
            }

        private:
            void Run() {
                std::vector<Leftovers> batch;
                std::unique_lock lock(mutex);
                for (;;) {
                    wake.wait(lock, [&] {
                        return stop || !queue.empty();
                    });
                    if (queue.empty())
                        return;
                    batch.swap(queue);
                    lock.unlock();
                    batch.clear();
                    lock.lock();
                }
            }
            std::mutex mutex;
            std::condition_variable wake;
            std::vector<Leftovers> queue;
            std::thread worker;
            bool stop = false;
        };
        ChunkRetirer& Retirer() {
            static ChunkRetirer retirer;
            return retirer;
        }
    }

    void Level::Clear() {
        std::lock_guard lock(mutex);
        ingestGeneration.fetch_add(1, std::memory_order_release);
        changeCounter++;
        clearCounter++;
        // Nothing can bring the old world back, not even at an earlier moment of the current epoch.
        const bool lostWorld = undoOn && !chunks.empty();
        if (!chunks.empty()) {
            // The next world starts with as many buckets, and so with the same order.
            auto world = std::make_unique<ChunkMap>();
            world->rehash(chunks.bucket_count());
            world->swap(chunks);
            Retirer().Retire({.column = {}, .world = std::move(world), .light = std::move(lightCache)});
        }
        activePistons.clear();
        javaStateEnabled.store(false, std::memory_order_release);
        loadedBounds = {};
        lightCache.reset();
        sharedJava = {};
        lodOnlyCount = 0;
        dirty.clear();
        undo.clear();
        loggedEpoch.clear();
        undoBytes = 0;
        undoFloor = currentEpoch.load() + (lostWorld ? 1 : 0);
    }

    bool Level::RemoveChunkIf(int cx, int cz, uint64_t incarnation) {
        std::lock_guard lock(mutex);
        const auto found = chunks.find({cx, cz});
        if (found == chunks.end() || (incarnation && found->second.incarnation != incarnation))
            return false;
        LogBefore(found->first);
        if (found->second.lodOnly)
            lodOnlyCount--;
        Retirer().Retire({.column = chunks.extract(found), .world = {}, .light = {}});
        if (chunks.empty())
            loadedBounds = {};
        dirty.push_back({{cx, cz}});
        changeCounter++;
        return true;
    }

    uint64_t Level::NowMs() {
        return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                         std::chrono::steady_clock::now().time_since_epoch())
                                         .count());
    }

    void Level::TouchNeighbors(int cx, int cz) {
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                const auto it = chunks.find({cx + dx, cz + dz});
                if (it != chunks.end())
                    Touch(it->first, it->second);
            }
    }

    void Level::PrioritizeBreak(int x, int z) {
        std::lock_guard lock(mutex);
        const ChunkPos pos{x >> 4, z >> 4};
        // A fresh edit is normally at the tail. Promote the existing notification
        // even when an earlier edit already queued this column.
        const auto entry = std::find_if(dirty.rbegin(), dirty.rend(), [&](const DirtyEntry& d) {
            return d.pos == pos;
        });
        if (entry == dirty.rend() || entry->localBreak)
            return;
        dirty.erase(std::prev(entry.base()));
        dirty.push_front({pos, true});
    }

    void Level::MarkAllDirty() {
        std::lock_guard lock(mutex);
        for (auto& [pos, chunk] : chunks)
            Touch(pos, chunk);
    }

    void Level::MarkBorderLight(const std::vector<ChunkPos>& changed) {
        if (changed.empty())
            return;
        std::lock_guard lock(mutex);
        for (const ChunkPos& pos : changed) {
            const auto it = chunks.find(pos);
            if (it == chunks.end())
                continue;
            ++it->second.borderLightVersion;
            Touch(it->first, it->second);
        }
    }

    bool Level::DrainDirty(std::vector<DirtyChunk>& out, bool wait, size_t limit) {
        std::shared_lock lock(mutex, std::defer_lock);
        std::unique_lock consumer(drainMutex, std::defer_lock);
        if (wait) {
            lock.lock();
            consumer.lock();
        } else if (!lock.try_lock() || !consumer.try_lock())
            return false;
        const size_t count = std::min(limit, dirty.size());
        out.reserve(out.size() + count);
        for (size_t i = 0; i < count; ++i) {
            const auto [pos, localBreak] = dirty.front();
            dirty.pop_front();
            const auto it = chunks.find(pos);
            DirtyChunk d;
            d.pos = pos;
            d.localBreak = localBreak;
            if (it != chunks.end()) {
                it->second.queued = false;
                d.exists = true;
                d.version = it->second.version;
                d.borderVersion = it->second.borderVersion + it->second.borderLightVersion;
                d.streaming = it->second.streaming;
                d.firstSeen = it->second.firstSeen;
                d.readyAt = it->second.readyAt;
                d.lodOnly = it->second.lodOnly;
            }
            out.push_back(d);
        }
        return true;
    }

    bool Level::PromoteLodOnly(int cx, int cz) {
        std::lock_guard lock(mutex);
        const auto it = chunks.find({cx, cz});
        if (it == chunks.end())
            return false;
        if (it->second.lodOnly) {
            LogBefore(it->first);
            it->second.lodOnly = false;
            lodOnlyCount--;
            it->second.version++;
            it->second.borderVersion++;
            Touch(it->first, it->second);
            changeCounter++;
        }
        return true;
    }

    bool Level::RemoveLodOnly(int cx, int cz) {
        std::lock_guard lock(mutex);
        const auto it = chunks.find({cx, cz});
        if (it == chunks.end() || !it->second.lodOnly)
            return false;
        LogBefore(it->first);
        chunks.erase(it);
        if (chunks.empty())
            loadedBounds = {};
        lodOnlyCount--;
        dirty.push_back({{cx, cz}});
        changeCounter++;
        return true;
    }

    bool Level::EnsureChunk(int cx, int cz, bool streaming, bool lodOnly) {
        std::lock_guard lock(mutex);
        changeCounter++;
        if (chunks.find({cx, cz}) == chunks.end())
            LogBefore({cx, cz});
        const auto [it, inserted] = chunks.try_emplace({cx, cz});
        if (inserted) {
            loadedBounds.Include(cx, cz);
            it->second.lodOnly = lodOnly;
            if (lodOnly)
                lodOnlyCount++;
            static std::atomic<uint64_t> loads{0};
            it->second.incarnation = loads.fetch_add(1, std::memory_order_relaxed) + 1;
            it->second.version = it->second.incarnation << 24;
            it->second.streaming = streaming;
            it->second.firstSeen = NowMs();
            it->second.readyAt = streaming ? 0 : it->second.firstSeen;
            Touch(it->first, it->second);
        }
        return inserted;
    }

    void Level::MarkComplete(int cx, int cz) {
        std::lock_guard lock(mutex);
        const auto it = chunks.find({cx, cz});
        if (it == chunks.end())
            return;
        it->second.ShareSections(sharedSections);
        if (!it->second.streaming)
            return;
        it->second.streaming = false;
        it->second.readyAt = NowMs();
        Touch(it->first, it->second);
        changeCounter++;
    }

    bool Level::HasSectionAt(int x, int y, int z) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({x >> 4, z >> 4});
        return it != chunks.end() && !it->second.lodOnly && it->second.HasSection(y);
    }

    uint64_t Level::AreaVersion(int cx, int cz) const {
        std::shared_lock lock(mutex);
        return AreaVersionHeld(cx, cz);
    }

    uint64_t Level::AreaVersionHeld(int cx, int cz) const {
        uint64_t h = 1469598103934665603ull;
        for (int dz = -1; dz <= 1; dz++)
            for (int dx = -1; dx <= 1; dx++) {
                const auto it = chunks.find({cx + dx, cz + dz});
                const uint64_t v = it == chunks.end() ? 0x9e3779b97f4a7c15ull : it->second.version + 1;
                h = (h ^ v) * 1099511628211ull;
            }
        return h;
    }

    bool Level::HasChunk(int cx, int cz) const {
        std::shared_lock lock(mutex);
        return chunks.contains({cx, cz});
    }

    bool Level::ColumnReady(int cx, int cz) const {
        std::shared_lock lock(mutex);
        const auto it = chunks.find({cx, cz});
        return it != chunks.end() && !it->second.streaming && !it->second.lodOnly;
    }

    bool Level::HasBlocks() const {
        std::shared_lock lock(mutex);
        return std::ranges::any_of(chunks, [](const auto& entry) {
            int lowest = 0, highest = 0;
            return entry.second.YRange(lowest, highest);
        });
    }

    void Level::SetSubChunk(int cx, int cz, int absSubY, const uint16_t* cells, const uint16_t* liquidCells) {
        if (absSubY < Chunk::MIN_Y / 16 || absSubY >= (Chunk::MIN_Y + Chunk::HEIGHT) / 16)
            return;
        const ChunkWriteTarget target = CaptureChunkWriteTarget(cx, cz);
        if (!target.incarnation)
            return;
        auto prepared = SectionBlocks::FromWire(cells, liquidCells);
        SetPreparedSubChunk(cx, cz, absSubY, std::move(prepared), target);
    }

    Level::ChunkWriteTarget Level::CaptureChunkWriteTarget(int cx, int cz) const {
        std::shared_lock lock(mutex);
        const auto found = chunks.find({cx, cz});
        return {IngestGeneration(), found == chunks.end() ? 0 : found->second.incarnation};
    }

    bool Level::SetPreparedSubChunk(int cx, int cz, int absSubY, SectionBlocks&& prepared,
                                    ChunkWriteTarget target) {
        if (absSubY < Chunk::MIN_Y / 16 || absSubY >= (Chunk::MIN_Y + Chunk::HEIGHT) / 16)
            return false;
        const int section = absSubY - Chunk::MIN_Y / 16;
        std::lock_guard lock(mutex);
        if (target.generation != IngestGeneration())
            return false;
        const auto found = chunks.find({cx, cz});
        if (found == chunks.end() || found->second.incarnation != target.incarnation)
            return false;
        if (found->second.SectionEquals(section, prepared))
            return true;
        LogBefore(found->first);
        changeCounter++;
        Chunk& chunk = found->second;
        chunk.SetSection(section, std::move(prepared));
        chunk.version++;
        chunk.borderVersion++;
        Touch(found->first, chunk);
        return true;
    }

    namespace {
        template <class Section>
        void ShareSection(std::shared_ptr<const Section>& section, std::weak_ptr<const Section>& latest) {
            if (!section)
                return;
            const auto other = latest.lock();
            if (other && (other == section || *other == *section))
                section = other;
            else
                latest = section;
        }
    }

    void Level::ShareJavaLight(JavaChunkLight& light) {
        for (size_t i = 0; i < light.sections.size(); ++i)
            ShareSection(light.sections[i], sharedJava.light[i]);
    }

    bool Level::SetJavaColumn(int cx, int cz, std::span<JavaColumnSection> sections, JavaChunkStates states,
                              JavaChunkLight light, uint32_t mask, bool full, ChunkWriteTarget target) {
        uint32_t seen = 0;
        for (const auto& section : sections) {
            if (section.y < Chunk::MIN_Y / 16 || section.y >= (Chunk::MIN_Y + Chunk::HEIGHT) / 16)
                return false;
            const uint32_t bit = 1u << (section.y - Chunk::MIN_Y / 16);
            if (seen & bit)
                return false;
            seen |= bit;
        }
        std::lock_guard lock(mutex);
        if (target.generation != IngestGeneration())
            return false;
        const auto found = chunks.find({cx, cz});
        if (found == chunks.end() || found->second.incarnation != target.incarnation)
            return false;
        Chunk& chunk = found->second;
        if (!full && chunk.javaStates && states.bottom == chunk.javaStates->bottom) {
            for (size_t i = 0; i < states.sections.size(); ++i) {
                if (mask & (1u << i))
                    continue;
                states.sections[i] = chunk.javaStates->sections[i];
                states.wireSections[i] = chunk.javaStates->wireSections[i];
            }
            states.pistons = chunk.javaStates->pistons;
        }
        if (!full && chunk.javaLight && light.bottom == chunk.javaLight->bottom)
            for (size_t i = 0; i < light.sections.size(); ++i)
                if (!light.sections[i])
                    light.sections[i] = chunk.javaLight->sections[i];
        LogBefore(found->first);
        for (auto& section : sections) {
            const int index = section.y - Chunk::MIN_Y / 16;
            if (!chunk.SectionEquals(index, section.blocks))
                chunk.SetSection(index, std::move(section.blocks));
            if (section.biomes && !chunk.BiomeSectionEquals(index, section.biomes->data()))
                chunk.SetBiomeSection(index, section.biomes->data());
        }
        for (size_t i = 0; i < states.sections.size(); ++i) {
            ShareSection(states.sections[i], sharedJava.states[i]);
            ShareSection(states.wireSections[i], sharedJava.wireStates[i]);
        }
        ShareJavaLight(light);
        chunk.javaStates = std::make_shared<const JavaChunkStates>(std::move(states));
        chunk.javaLight = std::make_shared<const JavaChunkLight>(std::move(light));
        javaStateEnabled.store(true, std::memory_order_release);
        ++chunk.version;
        ++chunk.borderVersion;
        ++changeCounter;
        TouchNeighbors(cx, cz);
        return true;
    }

    JavaChunkLight Level::JavaLightSnapshot(int cx, int cz) const {
        std::shared_lock lock(mutex);
        auto it = chunks.find({cx, cz});
        return it != chunks.end() && it->second.javaLight ? *it->second.javaLight : JavaChunkLight{};
    }

    void Level::SetJavaLighting(int cx, int cz, JavaChunkLight light, bool full) {
        std::lock_guard lock(mutex);
        auto found = chunks.find({cx, cz});
        if (found == chunks.end())
            return;
        auto& chunk = found->second;
        if (!full && chunk.javaLight)
            for (size_t i = 0; i < light.sections.size(); i++)
                if (!light.sections[i])
                    light.sections[i] = chunk.javaLight->sections[i];
        LogBefore(found->first);
        ShareJavaLight(light);
        chunk.javaLight = std::make_shared<const JavaChunkLight>(std::move(light));
        ++chunk.version;
        ++chunk.borderVersion;
        ++changeCounter;
        TouchNeighbors(cx, cz);
    }

    void Level::SetBiomeSubChunk(int cx, int cz, int absSubY, const uint8_t* cells) {
        const int baseY = absSubY * 16;
        if (baseY < Chunk::MIN_Y || baseY + 16 > Chunk::MIN_Y + Chunk::HEIGHT)
            return;

        std::lock_guard lock(mutex);
        const auto found = chunks.find({cx, cz});
        if (found == chunks.end())
            return;
        if (found->second.BiomeSectionEquals((baseY - Chunk::MIN_Y) >> 4, cells))
            return;
        LogBefore(found->first);
        changeCounter++;
        Chunk& chunk = found->second;
        chunk.SetBiomeSection((baseY - Chunk::MIN_Y) >> 4, cells);
        chunk.version++;
        chunk.borderVersion++;
        Touch(found->first, chunk);
    }
}
