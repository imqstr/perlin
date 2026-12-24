#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace perlin::gpu {
    // All layers of a chunk are stored in one contiguous allocation in its
    // arena page. Sorting the distant columns once by allocation order avoids
    // sorting hundreds of individual section/face ranges for every layer.
    class DistantTerrainOrder {
    public:
        void Invalidate() {
            valid = false;
        }

        template <class Visible> void Build(std::span<const Visible> visible) {
            if (valid)
                return;
            valid = true;
            usable = true;
            // Resolve the two scattered chunk reads once per column. Sorting
            // dense keys avoids following two pointers per comparison.
            indices.resize(visible.size());
            keys.resize(visible.size());
            for (size_t i = 0; i < visible.size(); ++i) {
                const auto& g = *visible[i].chunk;
                keys[i] = {g.page, g.iOff.front(), i};
            }
            std::ranges::sort(keys, [](const Key& a, const Key& b) {
                return a.page != b.page ? a.page < b.page : a.start < b.start;
            });
            for (size_t i = 0; i < keys.size(); ++i)
                indices[i] = keys[i].index;
            // The real allocator guarantees disjoint ranges, but keep the old
            // per-layer sort for inconsistent or nonstandard mesh descriptions.
            int page = -1;
            uint64_t end = 0;
            for (const size_t i : indices) {
                const auto& g = *visible[i].chunk;
                if (g.page == page && g.iOff.front() < end) {
                    usable = false;
                    break;
                }
                page = g.page;
                end = uint64_t{g.iOff.back()} + g.layerCount.back();
            }
        }

        template <class Visible>
        bool CanStream(std::span<const Visible> visible, int page, uint64_t nearEnd) const {
            if (!valid || !usable)
                return false;
            if (page < 0)
                return true;
            // Preserve the old near-tail merge: the first distant range in
            // camera order can extend the final near run before the far sort.
            // If any allocation could touch that tail, use the old algorithm.
            const auto it = std::upper_bound(indices.begin(), indices.end(), std::pair{page, nearEnd},
                                             [&](const auto& k, size_t i) {
                                                 const auto& g = *visible[i].chunk;
                                                 return k < std::pair{g.page, uint64_t{g.iOff.front()}};
                                             });
            if (it == indices.begin())
                return true;
            const auto& g = *visible[*(it - 1)].chunk;
            return g.page != page || nearEnd >= uint64_t{g.iOff.back()} + g.layerCount.back();
        }

        std::span<const size_t> Indices() const {
            return indices;
        }

    private:
        struct Key {
            int page;
            uint32_t start;
            size_t index;
        };
        std::vector<Key> keys;
        std::vector<size_t> indices;
        bool valid = false, usable = false;
    };
}
