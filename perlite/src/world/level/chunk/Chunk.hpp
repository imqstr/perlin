#pragma once
#include "world/level/chunk/ChunkSection.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace perlin::server {

    enum Dimension : int { kOverworld = 0, kNether = 1, kEnd = 2, kCustom = 3, kDimensionCount = 4 };

    // What structure generation leaves for the server once a new chunk is ready: a chest to fill
    // from a loot table, or a mob to spawn (villagers, golems, piglins).
    struct GeneratedExtra {
        enum Kind : uint8_t { Loot, Entity } kind = Loot;
        int x = 0, y = 0, z = 0;
        std::string text;
    };

    // The blocks and biomes of a chunk. Copies share their sections until one of them is written.
    class ChunkColumn {
    public:
        std::vector<GeneratedExtra> generated;
        bool generatedNow = false; // made by the generator, not loaded; cleared once the server has seen it
        uint64_t version = 0;

        uint16_t Get(int x, int y, int z) const;
        void Set(int x, int y, int z, uint16_t block);

        // Cells in the order of CellIndex.
        void SetSection(int section, const uint16_t* cells);
        void SetSection(int section, SectionBlocks&& blocks);
        void FillSection(int section, uint16_t block);

        const ChunkSection& SectionAt(int section) const {
            const SectionPtr& s = sections[static_cast<size_t>(section)];
            return s ? *s : kEmpty;
        }

        // A new column takes plain ids, which are fast to write. Call this once it is finished.
        void Pack();

        // The water around waterlogged blocks (kelp, seagrass, a slab placed in water).
        uint16_t GetLiquid(int x, int y, int z) const;
        void SetLiquid(int x, int y, int z, uint16_t block);

        // The biome at the surface: its index in the generator's table, and its network id.
        uint8_t GenBiome(int x, int z) const {
            return genBiomes[static_cast<size_t>(x * 16 + z)];
        }
        uint8_t NetBiome(int x, int z) const {
            return netBiomes[static_cast<size_t>(x * 16 + z)];
        }
        void SetBiome(int x, int z, uint8_t tableIndex, uint8_t networkId) {
            genBiomes[static_cast<size_t>(x * 16 + z)] = tableIndex;
            netBiomes[static_cast<size_t>(x * 16 + z)] = networkId;
        }

        // The biome of every block, as network ids. A flat world never sets them.
        bool HasBlockBiomes() const {
            return hasBlockBiomes;
        }
        uint8_t BlockNetBiome(int x, int y, int z) const;
        void SetBlockBiomes(int section, const uint8_t* networkIds);
        void SetBlockBiomes(int section, const ChunkSection& like);
        void FillBlockBiomes(int section, uint8_t networkId);
        std::vector<uint8_t> DecorationBiomes() const;

        ChunkColumn Clone() const;
        size_t Bytes() const;

        void EncodeNetwork(std::vector<uint8_t>& out, int dimension = kOverworld) const;
        void AppendBlockActors(std::vector<uint8_t>& out, int chunkX, int chunkZ,
                               int dimension = kOverworld) const;

    private:
        inline static const ChunkSection kEmpty;

        std::array<SectionPtr, kSections> sections;
        bool packed = false;
        bool hasBlockBiomes = false;
        std::array<uint8_t, 256> genBiomes{};
        std::array<uint8_t, 256> netBiomes = [] {
            std::array<uint8_t, 256> a{};
            a.fill(kDefaultBiome);
            return a;
        }();
    };
}
