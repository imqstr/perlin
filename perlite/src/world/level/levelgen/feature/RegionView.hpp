#pragma once
#include "world/level/chunk/Chunk.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace perlin::server::bedrock {
    // One above the highest solid block of the undecorated columns around a chunk, found when first asked for.
    class RawSurface {
    public:
        RawSurface(ChunkPos center, const ChunkColumn* const* region);
        int At(int x, int z);

    private:
        static constexpr int kSide = 80;
        ChunkPos center;
        const ChunkColumn* const* region;
        std::array<int16_t, kSide * kSide> heights;
    };

    // The blocks that one source chunk decorates with, in the order it writes them, by the chunk they fall in:
    // its own and the eight around it, row by row (z, then x).
    struct SourceBlocks {
        struct Write {
            int16_t y;
            uint8_t x, z;
            BlockId block;
        };
        std::array<std::vector<Write>, 9> chunks;
        static size_t Slot(int dx, int dz) {
            return static_cast<size_t>((dz + 1) * 3 + dx + 1);
        }
        // Writes the blocks that fall in the chunk `dx`, `dz` away from the source.
        void PlaceIn(ChunkColumn& chunk, int dx, int dz) const;
    };

    // The world as one source chunk decorates it: undecorated terrain under the source's own blocks.
    class RegionView final : public BlockView {
    public:
        // `region` holds the undecorated chunks around `center`.
        RegionView(ChunkPos center, ChunkPos source, const ChunkColumn* const* region, RawSurface& surface);
        BlockId Get(const IVec3& p) const override;
        void Set(const IVec3& p, BlockId block);
        static bool Contains(const IVec3& p) {
            return p.y >= kMinY && p.y < kMinY + kHeight;
        }
        // One above the highest solid block.
        int Surface(int x, int z) const;
        const ChunkColumn& Raw(int x, int z) const;

        SourceBlocks TakeBlocks();

        const Blocks& blocks = Blocks::Get();
        bool Air(const IVec3& p) const {
            return blocks.IsAir(Get(p));
        }
        // Water itself, not a plant that holds some.
        bool Water(const IVec3& p) const {
            const BlockEntry& entry = blocks.Entry(Get(p));
            return entry.liquid && entry.fluid == Fluid::Water;
        }
        bool Solid(const IVec3& p) const {
            return blocks.Entry(Get(p)).solid;
        }

    private:
        static constexpr int kReach = 24;
        static constexpr int kSide = 16 + 2 * kReach;
        size_t Column(int x, int z) const {
            return static_cast<size_t>((z - source.z * 16 + kReach) * kSide + (x - source.x * 16 + kReach));
        }
        uint32_t Key(const IVec3& p) const {
            return static_cast<uint32_t>(Column(p.x, p.z)) * kHeight + static_cast<uint32_t>(p.y - kMinY);
        }
        ChunkPos center, source;
        const ChunkColumn* const* region;
        RawSurface& rawSurface;
        SourceBlocks written;
        std::unordered_map<uint32_t, BlockId> changed;
        std::array<int16_t, kSide * kSide> changedTop; // one above the highest change of a column
        BlockId bedrock;
    };

    // A set of block names, whatever their states.
    class BlockKinds {
    public:
        BlockKinds(std::initializer_list<std::string_view> names);
        bool Contains(BlockId block) const {
            const uint16_t kind = Blocks::Get().Entry(block).kind;
            for (const uint16_t k : kinds) {
                if (k == kind) {
                    return true;
                }
            }
            return false;
        }

    private:
        std::vector<uint16_t> kinds;
    };

    // The first of two draws below the bound, minus the second.
    inline int Spread(MersenneTwister& random, int bound) {
        const int first = random.NextInt(bound);
        return first - random.NextInt(bound);
    }
}
