#pragma once
#include "world/actor/access/Level.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace perlin::server::actor {
    struct Blast {
        double x = 0, y = 0, z = 0;
        float power = 0;
        uint64_t source = 0;
        bool breakBlocks = true;
        bool fromTnt = false;
        std::string sourceType;
        uint32_t seed = 0;
        bool coarse = false; // fewer rays: only in ticks with hundreds of explosions
    };

    // The 4x4x4 bricks around the blasts of a tick: 0 unknown, 1 all air, 2 not. The threads that trace
    // the blasts fill it together.
    class BrickTable {
    public:
        void reset(const std::vector<Blast>& blasts);
        void clear() {
            sx = sy = sz = 0;
        }
        std::atomic<int8_t>* at(int bx, int by, int bz) const {
            const int ix = bx - ox, iy = by - oy, iz = bz - oz;
            if (ix < 0 || iy < 0 || iz < 0 || ix >= sx || iy >= sy || iz >= sz)
                return nullptr;
            return &states[(static_cast<size_t>(iy) * static_cast<size_t>(sz) + static_cast<size_t>(iz)) *
                               static_cast<size_t>(sx) +
                           static_cast<size_t>(ix)];
        }

    private:
        int ox = 0, oy = 0, oz = 0, sx = 0, sy = 0, sz = 0;
        std::unique_ptr<std::atomic<int8_t>[]> states;
        size_t capacity = 0;
    };

    // The blocks that a blast breaks. Only reads the world, so blasts can be traced side by side.
    std::vector<Block> tracedBlocks(const ChunkManager& world, const BrickTable& bricks, const Blast& blast);
}
