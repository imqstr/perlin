#pragma once
#include "world/level/block/Blocks.hpp"
#include "world/level/chunk/ChunkSection.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace perlin {

    struct PersistentBlockState {
        std::string name;
        StateList states;
    };

    using PersistentResolver = int32_t (*)(const PersistentBlockState&);
    void SetPersistentResolver(PersistentResolver resolver);

    struct PaletteStorage {
        int bitsPerBlock = 0;
        std::vector<uint32_t> words;
        std::vector<int32_t> palette;
        bool persistent = false;
    };

    struct SubChunkData {
        int version = 0;
        bool hasYIndex = false;
        int yIndex = 0;
        std::vector<PaletteStorage> storages;
    };

    class ChunkCodec {
    public:
        using CellIds = std::array<int32_t, kCells>;

        static const DimensionRange& Dimension(int dimensionId);
        static void SetDimension(int dimensionId, int minY, int heightRange);
        static void ResetDimensions();

        static bool ParseSubChunk(const uint8_t* data, size_t size, SubChunkData& out, size_t& consumed,
                                  const char** err = nullptr);

        static bool ParseColumn(const uint8_t* data, size_t size, uint32_t count, int firstSubY, int slots,
                                std::vector<std::pair<int, SubChunkData>>& out, size_t& consumed,
                                const char** err = nullptr);

        using BiomeCells = std::array<uint8_t, kCells>;
        // Decode a single biome storage, including the 0xff previous-storage marker.
        static bool ParseBiomeStorage(const uint8_t* data, size_t size, size_t& consumed, BiomeCells& cells,
                                      bool havePrevious);

        using CellIndices = std::array<uint16_t, kCells>;

        static bool ExpandIndices(const PaletteStorage& st, CellIndices& out);
        static bool Expand(const PaletteStorage& st, CellIds& out);

        // Bits an index takes for a palette of this size, as the game chooses them.
        static unsigned BitsFor(size_t paletteSize);
        static void PackIndices(std::vector<uint8_t>& out, const CellIndices& indices, unsigned bits);

        // Cells in wire order, as indices into the values in the order they first appear.
        struct WireCells {
            std::vector<uint16_t> palette;
            CellIndices indices;
        };
        // Empty cells all have the uniform value.
        static WireCells ToWire(const Cells16& cells, uint16_t uniform);
        static WireCells BiomesToWire(const ChunkSection& section);

        // The number that the network gives a block.
        using NetworkId = int32_t (*)(uint16_t id);
        static void WriteSubChunk(std::vector<uint8_t>& out, int yIndex, const SectionBlocks& section,
                                  NetworkId networkId);
        static void WriteBiomes(std::vector<uint8_t>& out, const ChunkSection& section);
        // One storage of any values in wire order.
        static void WriteStorage(std::vector<uint8_t>& out, const CellIds& cells);
    };

}
