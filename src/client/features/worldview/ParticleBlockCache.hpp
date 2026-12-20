#pragma once

#include "world/level/Level.hpp"

#include <array>
#include <bitset>
#include <cstdint>

namespace perlin::worldview {
    // Collision probes for neighbouring particles and multiple axes often hit
    // the same voxel. Keep the samples local to one simulation pass.
    class ParticleBlockCache {
    public:
        explicit ParticleBlockCache(const Level& level)
            : level(level), revision(level.changeCounter.load()) {}

        uint16_t Get(int x, int y, int z) {
            const auto current = level.changeCounter.load();
            if (current != revision) {
                valid.reset();
                revision = current;
            }
            const auto hash = static_cast<uint32_t>(x) * 73856093u ^ static_cast<uint32_t>(y) * 19349663u ^
                              static_cast<uint32_t>(z) * 83492791u;
            const size_t index = hash % entries.size();
            Entry& entry = entries[index];
            if (!valid[index] || entry.x != x || entry.y != y || entry.z != z) {
                entry = {x, y, z, level.GetBlock(x, y, z)};
                valid.set(index);
            }
            return entry.id;
        }

    private:
        struct Entry {
            int x, y, z;
            uint16_t id;
        };
        const Level& level;
        uint64_t revision;
        static constexpr size_t kSlots = 128;
        std::array<Entry, kSlots> entries;
        std::bitset<kSlots> valid;
    };
}
