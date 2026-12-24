#pragma once
#include "client/systems/actor/EntityTracker.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace perlin::interaction {
    // 1.8.9 looks for entities chunk by chunk, section by section, and in each section in the order in which
    // they came into it. The order decides when the player stands inside of several entities.
    class SectionOrder {
    public:
        using Rank = std::tuple<int, int, int, uint64_t>;

        // Once per tick, with the entities where the last tick left them.
        void update(const std::vector<entity::Entity>& entities) {
            ++tick;
            for (const auto& entity : entities) {
                const auto section = [](double at) {
                    return static_cast<int>(std::floor(at / 16.0));
                };
                const std::array<int, 3> now{section(entity.pos.x), section(entity.pos.z),
                                             std::clamp(section(entity.pos.y), 0, 15)};
                auto& place = places[entity.runtimeId];
                if (place.arrival == 0 || place.section != now || place.spawn != entity.spawnSerial) {
                    place.section = now;
                    place.spawn = entity.spawnSerial;
                    arrived.push_back(&place);
                }
                place.seen = tick;
            }
            // Those that move in the same tick do so in the order in which they spawned.
            std::ranges::sort(arrived, {}, &Place::spawn);
            for (Place* place : arrived) {
                place->arrival = ++arrivals;
            }
            arrived.clear();
            std::erase_if(places, [this](const auto& entry) {
                return entry.second.seen != tick;
            });
        }

        Rank rank(uint64_t entity) const {
            const auto found = places.find(entity);
            if (found == places.end()) {
                return {0, 0, 0, UINT64_MAX};
            }
            const auto& [section, spawn, arrival, seen] = found->second;
            return {section[0], section[1], section[2], arrival};
        }

    private:
        struct Place {
            std::array<int, 3> section{};
            uint64_t spawn = 0, arrival = 0, seen = 0;
        };
        std::unordered_map<uint64_t, Place> places;
        std::vector<Place*> arrived;
        uint64_t arrivals = 0, tick = 0;
    };
}
