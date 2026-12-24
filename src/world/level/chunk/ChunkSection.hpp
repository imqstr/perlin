#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace perlin {
    struct ChunkPos {
        int32_t x = 0, z = 0;
        bool operator==(const ChunkPos&) const = default;
    };

    struct ChunkPosHash {
        size_t operator()(const ChunkPos& p) const noexcept {
            // Power-of-two bucket tables must see both coordinates in their low bits.
            uint64_t v =
                (static_cast<uint64_t>(static_cast<uint32_t>(p.x)) << 32) | static_cast<uint32_t>(p.z);
            v = (v ^ (v >> 30)) * 0xbf58476d1ce4e5b9ull;
            v = (v ^ (v >> 27)) * 0x94d049bb133111ebull;
            return static_cast<size_t>(v ^ (v >> 31));
        }
    };

    constexpr int kMinY = -64;
    constexpr int kHeight = 384;
    constexpr int kSections = kHeight / 16;
    constexpr int kCells = 4096;
    constexpr uint8_t kDefaultBiome = 1;

    struct DimensionRange {
        int minY = kMinY;
        int height = kHeight;
        int MaxY() const {
            return minY + height - 1;
        }
        int FirstSection() const {
            return (minY - kMinY) >> 4;
        }
        int SectionCount() const {
            return (height + 15) >> 4;
        }
        int MinSubChunk() const {
            return minY >> 4;
        }
    };

    // The vanilla range of a dimension by its number: 1 is the nether, 2 the end.
    constexpr DimensionRange RangeOf(int dimension) {
        return dimension == 1   ? DimensionRange{0, 128}
               : dimension == 2 ? DimensionRange{0, 256}
                                : DimensionRange{};
    }

    // Chunks keep whole layers together: y, then z, then x.
    constexpr int CellIndex(int x, int y, int z) {
        return ((y & 15) << 8) | (z << 4) | x;
    }

    // The network and the disk keep whole columns together: x, then z, then y.
    constexpr int WireIndex(int x, int y, int z) {
        return (x << 8) | (z << 4) | (y & 15);
    }

    // Between the two orders. The conversion is its own inverse.
    constexpr int SwapOrder(int cell) {
        return ((cell & 15) << 8) | (cell & 0xF0) | (cell >> 8);
    }
    void SwapOrder(const uint16_t* from, uint16_t* to);

    // The 4096 cells of a section: bytes into a palette, or plain ids when a palette does not pay off.
    class Cells16 {
    public:
        bool Empty() const {
            return !narrow && !wide;
        }
        uint16_t Get(int cell) const {
            return narrow ? palette[narrow[static_cast<size_t>(cell)]] : wide[static_cast<size_t>(cell)];
        }
        void Reset();
        void Fill(uint16_t value);
        void Set(int cell, uint16_t value);
        void Load(const uint16_t* cells);
        void LoadLayers(const uint16_t* column);
        // Plain ids are faster to write. Pack turns them into a palette where one fits.
        void FillPlain(uint16_t value);
        void LoadPlain(const uint16_t* cells);
        void Pack();
        void CopyOut(int cell, int n, uint16_t* out) const;
        bool AllZero(int cell, int n) const;
        bool Equals(const Cells16& other) const;
        size_t Bytes() const;
        Cells16 Clone() const;

        // False when no cell can match; a palette may still name a block that is gone.
        template <class Predicate> bool MayContain(Predicate&& matches) const {
            if (narrow)
                return std::ranges::any_of(palette, matches);
            uint16_t last = wide[0];
            if (matches(last))
                return true;
            for (size_t i = 1; i < kCells; i++) {
                if (wide[i] != last && matches(wide[i]))
                    return true;
                last = wide[i];
            }
            return false;
        }

        const uint8_t* Indices() const {
            return narrow.get();
        }
        const std::vector<uint16_t>& Palette() const {
            return palette;
        }
        const uint16_t* Plain() const {
            return wide.get();
        }

    private:
        void Widen();
        std::unique_ptr<uint8_t[]> narrow;
        std::unique_ptr<uint16_t[]> wide;
        std::vector<uint16_t> palette;
    };

    // The blocks of a section and the second layer with the water around them.
    struct SectionBlocks {
        Cells16 blocks;
        Cells16 liquid;
        uint16_t uniform = 0;

        // From cells in wire order.
        static SectionBlocks FromWire(const uint16_t* cells, const uint16_t* liquidCells = nullptr);
        static SectionBlocks FromCells(const uint16_t* cells);

        bool Uniform() const {
            return blocks.Empty();
        }
        uint16_t Block(int cell) const {
            return blocks.Empty() ? uniform : blocks.Get(cell);
        }
        uint16_t Liquid(int cell) const {
            return liquid.Empty() ? uint16_t(0) : liquid.Get(cell);
        }
        void SetBlock(int cell, uint16_t id) {
            if (blocks.Empty()) {
                if (id == uniform)
                    return;
                blocks.Fill(uniform);
            }
            blocks.Set(cell, id);
        }
        void SetLiquid(int cell, uint16_t id) {
            if (!liquid.Empty() || id != 0)
                liquid.Set(cell, id);
        }
        template <class Predicate> bool MayContain(Predicate&& matches) const {
            return blocks.Empty() ? matches(uniform) : blocks.MayContain(matches);
        }
        SectionBlocks Clone() const;
        bool Equals(const SectionBlocks& other) const;
        size_t Bytes() const {
            return blocks.Bytes() + liquid.Bytes();
        }
    };

    // Chunks share sections: a writer takes its own copy first, see OwnSection.
    struct ChunkSection : SectionBlocks {
        std::shared_ptr<const std::array<uint8_t, kCells>> biomes;
        uint8_t uniformBiome = kDefaultBiome;

        uint8_t Biome(int cell) const {
            return biomes ? (*biomes)[static_cast<size_t>(cell)] : uniformBiome;
        }
        void FillBiomes(uint8_t biome) {
            biomes.reset();
            uniformBiome = biome;
        }
        void SetBiomes(const uint8_t* cells);
        bool EqualsWithBiomes(const ChunkSection& other) const;
        size_t Bytes() const {
            return sizeof(*this) + SectionBlocks::Bytes() + (biomes ? kCells : 0);
        }
    };

    using SectionPtr = std::shared_ptr<ChunkSection>;
    ChunkSection& OwnSection(SectionPtr& section);
    // Turns plain ids into a palette, in a copy when the section is shared.
    void PackSection(SectionPtr& section);
}
