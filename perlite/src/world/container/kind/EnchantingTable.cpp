#include "world/container/kind/EnchantingTable.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"

#include <cstdlib>

namespace perlin::server {
    int BookshelvesAround(const BlockWorld& blocks, const BlockPos& table) {
        const uint16_t shelf = BlockCatalog::Instance().DefaultBlock("minecraft:bookshelf");
        int shelves = 0;
        for (int dx = -2; dx <= 2; dx++)
            for (int dz = -2; dz <= 2; dz++)
                for (int dy = 0; dy <= 1; dy++)
                    if ((std::abs(dx) == 2 || std::abs(dz) == 2) &&
                        blocks.Read(table.Offset(dx, dy, dz)) == shelf &&
                        blocks.Read(table.Offset(dx / 2, dy, dz / 2)) == BlockRegistry::kAir)
                        shelves++;
        return shelves;
    }
}
