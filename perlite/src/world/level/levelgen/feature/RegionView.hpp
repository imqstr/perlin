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

    // The world as one source chunk decorates it: undecorated terrain under the source's own blocks. Those
    // that fall in the destination chunk are written there.
    class RegionView final : public BlockView {
    public:
        RegionView(ChunkPos destination, ChunkPos source, const ChunkColumn* const* region, ChunkColumn& out,
                   RawSurface& surface);
        BlockId Get(const IVec3& p) const override;
        void Set(const IVec3& p, BlockId block);
        static bool Contains(const IVec3& p) {
            return p.y >= kMinY && p.y < kMinY + kHeight;
        }
        // One above the highest solid block.
        int Surface(int x, int z) const;
        const ChunkColumn& Raw(int x, int z) const;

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
        ChunkPos destination, source;
        const ChunkColumn* const* region;
        ChunkColumn& out;
        RawSurface& rawSurface;
        std::unordered_map<uint32_t, BlockId> changed;
        std::array<int16_t, kSide * kSide> changedTop; // one above the highest change of a column
        BlockId water, bedrock;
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
