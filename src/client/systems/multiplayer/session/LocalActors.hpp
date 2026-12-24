#pragma once
#include "client/systems/model/EntityTracker.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace perlin::session {
    struct PacketObservers;

    // The actors that mods add, each with the mod that owns it.
    class LocalActors {
    public:
        LocalActors(entity::EntityTracker& tracker, PacketObservers& observers);

        // Returns the runtime ID of the actor, or zero.
        uint64_t Spawn(const std::string& owner, const entity::LocalActor& actor, uint64_t ownRuntimeId);
        bool Update(const std::string& owner, uint64_t id, const entity::LocalActor& actor);
        bool Remove(const std::string& owner, uint64_t id);
        std::optional<entity::LocalActor> Find(const std::string& owner, uint64_t id) const;
        std::vector<std::pair<uint64_t, entity::LocalActor>> OwnedBy(const std::string& owner) const;
        // Removes the actors whose mod does not run any more.
        void Sweep(const std::set<std::string>& running);
        void Clear();
        // Applies one change from a recording.
        void Replay(const std::vector<uint8_t>& record);

    private:
        struct Owned {
            std::string owner;
            entity::LocalActor actor;
        };

        void Record(uint64_t id, bool removed, const entity::LocalActor& actor = {});

        entity::EntityTracker& tracker;
        PacketObservers& observers;
        std::map<uint64_t, Owned> actors;
    };
}
