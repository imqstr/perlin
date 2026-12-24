#pragma once
// Legacy cave and canyon carvers: each chunk within 8 of the one carved may start tunnels, rooms and a canyon
// from its large-feature seed; their ellipsoid steps are cut into the chunk, filled from the aquifer below its
// level.

#include "world/level/levelgen/ChunkCache.hpp"
#include "world/level/levelgen/bedrock/Fill.hpp"

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace perlin::server::bedrock {

    class Carvers {
    public:
        explicit Carvers(uint32_t levelSeed);
        void Carve(AquiferSampler& aquifer, ProtoChunk& chunk) const;

        struct Segment {
            float center[3];
            float horizontalRadius, verticalRadius, floorLevel;
            int step, length;
            float thickness;
        };
        struct Step {
            float center[3];
            float horizontalRadius, verticalRadius;
            int remaining;
        };
        struct Canyon {
            float thickness;
            std::array<float, 320> widths;
            std::vector<Step> steps;
        };
        struct Plan {
            std::array<std::vector<Segment>, 2> caves;
            std::optional<Canyon> canyon;
        };

    private:
        // The plans of a square of start chunks, null for those that start nothing.
        static constexpr int kTileShift = 3, kTile = 1 << kTileShift;
        using PlanTile = std::array<std::unique_ptr<const Plan>, static_cast<size_t>(kTile* kTile)>;
        Plan PlanAt(int x, int z) const;
        PlanTile TileAt(int tileX, int tileZ) const;
        uint32_t levelSeed;
        std::pair<uint32_t, uint32_t> multipliers;
        std::vector<uint8_t> flags; // what each block id allows
        uint16_t sandstone, grass;
        mutable ChunkCache<PlanTile> plans;
    };
}
