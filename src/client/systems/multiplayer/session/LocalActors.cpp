#include "client/systems/multiplayer/session/LocalActors.hpp"
#include "client/systems/multiplayer/session/PacketObservers.hpp"

#include <mutex>
#include <utility>

namespace perlin::session {
    LocalActors::LocalActors(entity::EntityTracker& tracker, PacketObservers& Observers())
        : tracker(tracker), observers(Observers()) {}

    void LocalActors::Record(uint64_t id, bool removed, const entity::LocalActor& actor) {
        if (!Observers().tapActive.load(std::memory_order_acquire))
            return;
        const auto data = entity::EncodeLocalActor(id, removed, actor);
        std::lock_guard lock(Observers().tapMutex);
        if (Observers().recordTap)
            Observers().recordTap(recording::Incoming, entity::kLocalActorRecord, data);
    }

    void LocalActors::Replay(const std::vector<uint8_t>& record) {
        uint64_t id = 0;
        bool removed = false;
        entity::LocalActor actor;
        if (!entity::DecodeLocalActor(record, id, removed, actor))
            return;
        if (removed) {
            tracker.RemoveLocalActor(id);
            actors.erase(id);
        } else if ((actors.contains(id) || actors.size() < entity::kLocalActorLimit) &&
                   tracker.UpsertLocalActor(id, actor))
            actors[id] = {"", std::move(actor)};
    }

    uint64_t LocalActors::Spawn(const std::string& owner, const entity::LocalActor& actor,
                                uint64_t ownRuntimeId) {
        if (owner.empty() || !entity::ValidLocalActor(actor))
            return 0;
        if (actors.size() >= entity::kLocalActorLimit)
            return 0;
        // Keep IDs distinct across sessions, including replay restarts.
        static uint64_t next = entity::kLocalActorIdBase;
        constexpr int kMaxIdAttempts = 1024;
        for (int attempt = 0; attempt < kMaxIdAttempts; ++attempt) {
            const uint64_t id = next++;
            if (!entity::IsLocalActorId(id))
                return 0;
            if (id == ownRuntimeId || actors.contains(id))
                continue;
            if (!tracker.UpsertLocalActor(id, actor))
                continue;
            actors.emplace(id, Owned{owner, actor});
            Record(id, false, actor);
            return id;
        }
        return 0;
    }

    bool LocalActors::Update(const std::string& owner, uint64_t id, const entity::LocalActor& actor) {
        if (!entity::ValidLocalActor(actor))
            return false;
        auto it = actors.find(id);
        if (it == actors.end() || it->second.owner != owner || owner.empty() ||
            !tracker.UpsertLocalActor(id, actor))
            return false;
        it->second.actor = actor;
        Record(id, false, actor);
        return true;
    }

    bool LocalActors::Remove(const std::string& owner, uint64_t id) {
        auto it = actors.find(id);
        if (it == actors.end() || it->second.owner != owner || owner.empty())
            return false;
        tracker.RemoveLocalActor(id);
        actors.erase(it);
        Record(id, true);
        return true;
    }

    std::vector<std::pair<uint64_t, entity::LocalActor>>
    LocalActors::OwnedBy(const std::string& owner) const {
        std::vector<std::pair<uint64_t, entity::LocalActor>> out;
        for (const auto& [id, owned] : actors)
            if (!owner.empty() && owned.owner == owner)
                out.emplace_back(id, owned.actor);
        return out;
    }

    std::optional<entity::LocalActor> LocalActors::Find(const std::string& owner, uint64_t id) const {
        const auto it = actors.find(id);
        if (owner.empty() || it == actors.end() || it->second.owner != owner)
            return std::nullopt;
        return it->second.actor;
    }

    void LocalActors::Sweep(const std::set<std::string>& running) {
        for (auto it = actors.begin(); it != actors.end();) {
            if (it->second.owner.empty() || running.contains(it->second.owner)) {
                ++it;
                continue;
            }
            tracker.RemoveLocalActor(it->first);
            Record(it->first, true);
            it = actors.erase(it);
        }
    }

    void LocalActors::Clear() {
        for (const auto& [id, actor] : actors) {
            tracker.RemoveLocalActor(id);
            Record(id, true);
        }
        actors.clear();
    }
}
