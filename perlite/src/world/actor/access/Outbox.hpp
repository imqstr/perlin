#pragma once
#include <cstdint>
#include <entt/entity/entity.hpp>
#include <vector>

namespace perlin::server::actor {
    // News about actors that the next sync tells the players.
    struct Outbox {
        struct Event {
            uint64_t actor = 0;
            int event = 0;
        };
        struct Taken {
            uint64_t actor = 0, by = 0;
        };
        std::vector<entt::entity> spawned;
        std::vector<Event> events;
        std::vector<Taken> taken;
        std::vector<uint64_t> gone;
    };
}
