#pragma once
#include "server/blocks/BlockWorld.hpp"

namespace perlin::server {
    // The bookshelves two blocks from the table that have air between them and it.
    int BookshelvesAround(const BlockWorld& blocks, const BlockPos& table);
}
