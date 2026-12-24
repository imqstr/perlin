#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace perlin::gpu {
    // A frame-local flat set: no node allocations when streamed chunks change.
    // Keep first-occurrence order at the caller (record allocation depends on it).
    class ChunkChangeSet {
    public:
        // Call Reset with the maximum number of insertions for this pass.
        void Reset(size_t expected) {
            const size_t capacity = std::bit_ceil(std::max<size_t>(8, expected * 2));
            if (slots.size() < capacity) {
                slots.assign(capacity, {});
                generation = 1;
            } else if (++generation == 0) {
                std::ranges::fill(slots, Slot{});
                generation = 1;
            }
        }

        bool Insert(int64_t key, bool lod) {
            uint64_t hash = static_cast<uint64_t>(key) ^ (lod ? 0x9e3779b97f4a7c15ull : 0ull);
            hash = (hash ^ (hash >> 30)) * 0xbf58476d1ce4e5b9ull;
            hash = (hash ^ (hash >> 27)) * 0x94d049bb133111ebull;
            hash ^= hash >> 31;
            const size_t mask = slots.size() - 1;
            size_t index = static_cast<size_t>(hash) & mask;
            for (;;) {
                Slot& slot = slots[index];
                if (slot.generation != generation) {
                    slot = {key, generation, lod};
                    return true;
                }
                if (slot.key == key && slot.lod == lod)
                    return false;
                index = (index + 1) & mask;
            }
        }

    private:
        struct Slot {
            int64_t key = 0;
            uint32_t generation = 0;
            bool lod = false;
        };
        std::vector<Slot> slots;
        uint32_t generation = 0;
    };
}
