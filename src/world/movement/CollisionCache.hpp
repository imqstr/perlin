#pragma once

#include "world/movement/Support.hpp"
#include "world/movement/CacheDifference.hpp"

#include <bit>
#include <vector>

namespace perlin::physics::bds {
    struct CachedBlockMetadata {
        uint64_t block = 0;
        BlockPosition position{};
    };

    struct CollisionRecord {
        CollisionBox box;
        CachedBlockMetadata metadata;
        bool preserveHorizontalMotion = false;
    };

    struct CollisionCache {
        CollisionBox region = [] {
            CollisionBox bounds;
            bounds.fill(std::bit_cast<float>(uint32_t{0xFFFFFFFF}));
            return bounds;
        }();
        std::vector<CollisionBox> shapes;
        std::vector<CachedBlockMetadata> blocks;
        bool preserveHorizontalMotion = false;
    };

    inline void AppendCollisionRecords(CollisionCache& cache, const CollisionBox& region,
                                       std::span<const CollisionRecord> records) {
        cache.shapes.reserve(cache.shapes.size() + records.size());
        cache.blocks.reserve(cache.blocks.size() + records.size());
        cache.preserveHorizontalMotion = false;
        for (const auto& record : records) {
            cache.shapes.push_back(record.box);
            cache.blocks.push_back(record.metadata.block ? record.metadata : CachedBlockMetadata{});
            cache.preserveHorizontalMotion |= record.preserveHorizontalMotion;
        }
        cache.region = region;
    }

    // The parts of a region that the shapes collected for another one do not cover.
    inline std::vector<CollisionBox> UncoveredRegions(const CollisionBox& region, const CollisionBox& known) {
        bool contained = true;
        for (int axis = 0; axis < 3; ++axis)
            contained &= region[axis] >= known[axis] && !(region[axis] > known[axis + 3]) &&
                         region[axis + 3] >= known[axis] && !(region[axis + 3] > known[axis + 3]);
        if (contained)
            return {};
        const bool apart = known[0] >= known[3] || !(known[4] > known[1]) || !(known[5] > known[2]) ||
                           !(known[3] > region[0]) || known[0] >= region[3] || region[1] >= known[4] ||
                           !(region[4] > known[1]) || region[2] >= known[5] || !(region[5] > known[2]);
        return apart ? std::vector<CollisionBox>{region} : CacheRegionDifference(region, known);
    }

    template <class Query>
    bool RefreshCollisionCache(CollisionCache& cache, const CollisionBox& region, Query&& query) {
        const auto regions = UncoveredRegions(region, cache.region);
        if (regions.empty())
            return false;
        std::vector<CollisionRecord> records;
        for (const auto& part : regions) {
            auto incoming = query(part);
            records.insert(records.end(), incoming.begin(), incoming.end());
        }
        AppendCollisionRecords(cache, region, records);
        return true;
    }
}
