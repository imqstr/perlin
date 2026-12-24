#pragma once
#include <cstdint>
#include <entt/entity/registry.hpp>
#include <unordered_map>
#include <vector>

namespace perlin::server::actor {
    // The ids of players are below, and every dimension has its own range.
    constexpr uint64_t kFirstActorId = 5'000'000;
    constexpr uint64_t kActorIdsPerDimension = 1'000'000'000'000;
    constexpr uint64_t firstActorId(int dimension) {
        return kFirstActorId + static_cast<uint64_t>(dimension) * kActorIdsPerDimension;
    }

    // The actors of a dimension in the order they appeared, and by the id that clients, plugins and
    // saves know them by. Dropped items take no part in the turns and keep their own list.
    struct Roster {
        uint64_t nextId = kFirstActorId;
        std::vector<entt::entity> actors, items;
        std::unordered_map<uint64_t, entt::entity> byId;

        entt::entity find(uint64_t id) const {
            const auto it = byId.find(id);
            return it == byId.end() ? entt::null : it->second;
        }
    };

    // Calls visit for every actor of the list, also for those that appear on the way.
    template <class Visit>
    void eachOf(const entt::registry& world, const std::vector<entt::entity>& list, Visit&& visit) {
        for (size_t i = 0; i < list.size(); ++i) {
            if (const auto actor = list[i]; world.valid(actor)) {
                visit(actor);
            }
        }
    }
}
