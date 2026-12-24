#pragma once
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace perlin::gpu {
    // Numbers equal keys in the order in which they first appear.
    template <size_t Words> class KeyGroups {
    public:
        using Key = std::array<uint32_t, Words>;

        void Reset(size_t mostKeys) {
            keys.clear();
            table.assign(std::bit_ceil(std::max<size_t>(1, mostKeys) * 2), 0);
        }

        uint32_t Of(const Key& key) {
            uint64_t hash = 0x9E3779B97F4A7C15ull;
            for (const uint32_t word : key)
                hash = (hash ^ word) * 0x100000001B3ull;
            const size_t mask = table.size() - 1;
            size_t at = static_cast<size_t>(hash ^ (hash >> 29)) & mask;
            while (table[at] && keys[table[at] - 1] != key)
                at = (at + 1) & mask;
            if (!table[at]) {
                keys.push_back(key);
                table[at] = static_cast<uint32_t>(keys.size());
            }
            return table[at] - 1;
        }

        const std::vector<Key>& Keys() const {
            return keys;
        }

    private:
        std::vector<Key> keys;
        std::vector<uint32_t> table; // group number + 1, zero while free
    };
}
