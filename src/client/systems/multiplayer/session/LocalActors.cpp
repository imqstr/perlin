#include "client/systems/multiplayer/GameSession.hpp"
#include "util/Log.hpp"
#include <mutex>

namespace perlin {
    void GameSession::RecordLocalActor(uint64_t id, bool removed, const entity::LocalActor& actor) {
        if (!observers.tapActive.load(std::memory_order_acquire))
            return;
        const auto data = entity::EncodeLocalActor(id, removed, actor);
        std::lock_guard lock(observers.tapMutex);
        if (observers.recordTap)
            observers.recordTap(recording::Incoming, entity::kLocalActorRecord, data);
    }

    void GameSession::InjectIncoming(uint32_t id, const std::vector<uint8_t>& body) {
        if (id != entity::kLocalActorRecord) {
            if (javaSession && IsReplay()) {
                java::Reader in{body};
                if (!javaPackets.Handle(id, in))
                    Log("replay", "skipped Java packet {} ({} bytes)", id, body.size());
            } else {
                bedrockSession.DispatchPacket(id, body, true);
            }
            return;
        }
        if (!IsReplay())
            return;
        uint64_t actorId = 0;
        bool removed = false;
        entity::LocalActor actor;
        if (!entity::DecodeLocalActor(body, actorId, removed, actor))
            return;
        if (removed) {
            entities.RemoveLocalActor(actorId);
            localActors.erase(actorId);
        } else if ((localActors.contains(actorId) || localActors.size() < entity::kLocalActorLimit) &&
                   entities.UpsertLocalActor(actorId, actor))
            localActors[actorId] = {"", std::move(actor)};
    }

    uint64_t GameSession::SpawnLocalActor(const std::string& owner, const entity::LocalActor& actor) {
        if (owner.empty() || !entity::ValidLocalActor(actor) || GetState() != State::InGame)
            return 0;
        if (localActors.size() >= entity::kLocalActorLimit)
            return 0;
        // Keep IDs distinct across sessions, including replay restarts.
        static uint64_t next = entity::kLocalActorIdBase;
        constexpr int kMaxIdAttempts = 1024;
        for (int attempt = 0; attempt < kMaxIdAttempts; ++attempt) {
            const uint64_t id = next++;
            if (!entity::IsLocalActorId(id))
                return 0;
            if (id == motionState.RuntimeId() || localActors.contains(id))
                continue;
            if (!entities.UpsertLocalActor(id, actor))
                continue;
            localActors.emplace(id, OwnedLocalActor{owner, actor});
            RecordLocalActor(id, false, actor);
            return id;
        }
        return 0;
    }
    bool GameSession::UpdateLocalActor(const std::string& owner, uint64_t id,
                                       const entity::LocalActor& actor) {
        if (!entity::ValidLocalActor(actor))
            return false;
        auto it = localActors.find(id);
        if (it == localActors.end() || it->second.owner != owner || owner.empty() ||
            !entities.UpsertLocalActor(id, actor))
            return false;
        it->second.actor = actor;
        RecordLocalActor(id, false, actor);
        return true;
    }
    bool GameSession::RemoveLocalActor(const std::string& owner, uint64_t id) {
        auto it = localActors.find(id);
        if (it == localActors.end() || it->second.owner != owner || owner.empty())
            return false;
        entities.RemoveLocalActor(id);
        localActors.erase(it);
        RecordLocalActor(id, true);
        return true;
    }
    std::vector<std::pair<uint64_t, entity::LocalActor>>
    GameSession::LocalActors(const std::string& owner) const {
        std::vector<std::pair<uint64_t, entity::LocalActor>> out;
        for (const auto& [id, owned] : localActors)
            if (!owner.empty() && owned.owner == owner)
                out.emplace_back(id, owned.actor);
        return out;
    }
    std::optional<entity::LocalActor> GameSession::FindLocalActor(const std::string& owner,
                                                                  uint64_t id) const {
        const auto it = localActors.find(id);
        if (owner.empty() || it == localActors.end() || it->second.owner != owner)
            return std::nullopt;
        return it->second.actor;
    }
    void GameSession::SweepLocalActors(const std::set<std::string>& running) {
        for (auto it = localActors.begin(); it != localActors.end();) {
            if (it->second.owner.empty() || running.contains(it->second.owner)) {
                ++it;
                continue;
            }
            entities.RemoveLocalActor(it->first);
            RecordLocalActor(it->first, true);
            it = localActors.erase(it);
        }
    }
    void GameSession::ClearLocalActors() {
        for (const auto& [id, actor] : localActors) {
            entities.RemoveLocalActor(id);
            RecordLocalActor(id, true);
        }
        localActors.clear();
    }

}
