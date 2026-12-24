#pragma once
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Waterlog.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"
#include "world/level/structure/Structures.hpp"

#include <array>
#include <utility>

namespace perlin::server::structure {
    // A chunk by local x and z, for features that stay inside it.
    struct LocalChunk {
        ChunkColumn& column;
        int minY, maxY;

        static bool Inside(int x, int z) {
            return x >= 0 && x <= 15 && z >= 0 && z <= 15;
        }
        uint16_t Get(int x, int y, int z) const {
            return Inside(x, z) && y >= minY && y <= maxY ? column.Get(x, y, z) : BlockRegistry::kAir;
        }
        void Set(int x, int y, int z, uint16_t block) {
            if (Inside(x, z) && y > minY && y <= maxY) {
                waterlog::SetGenerated(column, x, y, z, block);
            }
        }
        // By name, so that stairs count as open too.
        bool Solid(int x, int y, int z) const {
            const uint16_t block = Get(x, y, z);
            if (block == BlockRegistry::kAir) {
                return false;
            }
            const std::string& name = bedrock::Blocks::Get().NameOf(block);
            return !name.contains("water") && !name.contains("lava") && !name.contains("air");
        }
    };

    constexpr std::array<std::pair<int, int>, 4> kSides = {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};

    inline uint16_t DefaultBlock(const char* name) {
        return BlockCatalog::Instance().DefaultBlock(name);
    }
}
