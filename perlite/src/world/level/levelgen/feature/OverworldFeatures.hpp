#pragma once
#include "world/level/chunk/Chunk.hpp"
#include "world/level/levelgen/ChunkCache.hpp"
#include "world/level/levelgen/feature/Features.hpp"

#include <array>
#include <bitset>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace perlin::server::bedrock {
    // Ores, trees and plants of the Overworld, placed by rules in a fixed order.
    class OverworldFeatures {
    public:
        explicit OverworldFeatures(int64_t seed);
        // `region` holds the undecorated chunks around (see Generator.hpp).
        void Decorate(ChunkPos pos, const ChunkColumn* const region[], ChunkColumn& out) const;

        struct Rule {
            uint32_t salt;
            std::bitset<256> biomes;
            int count;
            double chance;
            // Heights to pick from, or the surface.
            std::optional<std::pair<int, int>> heights;
            Feature feature;
        };
        const std::vector<Rule>& Rules() const {
            return rules;
        }

    private:
        SourceBlocks BlocksOf(ChunkPos source, ChunkPos center, const ChunkColumn* const region[],
                              RawSurface& surface) const;

        uint32_t seed;
        BlockId water;
        std::pair<uint32_t, uint32_t> multipliers;
        std::vector<Rule> rules;
        std::array<size_t, 3> passEnds{}; // underground, surface, flowers
        mutable ChunkCache<SourceBlocks> sources{1024};
    };
}
