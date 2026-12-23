// Bedrock biome cells must survive disk, clone and network encoding without quart downsampling.
#include "world/level/chunk/Chunk.hpp"
#include "world/level/storage/WorldStorage.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BiomeVolume.hpp"
#include "support/ChunkCodec.hpp"
#include "util/VarInt.hpp"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
using namespace perlin::server;
using perlin::BlockRegistry;
#define REQUIRE(x)                                                                                           \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #x);                                        \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)

static void BiomePointQueries() {
    using namespace perlin::server::bedrock;
    auto sample = [](int x, int y, int z) {
        return static_cast<int>((static_cast<uint32_t>(x) * 73u ^ static_cast<uint32_t>(y) * 193u ^
                                 static_cast<uint32_t>(z) * 39u) >>
                                    3 &
                                15u);
    };
    const int levels = SampleLevels(kHeight);
    for (const ChunkPos pos : {ChunkPos{-3, -1}, ChunkPos{0, 0}, ChunkPos{7, -9}}) {
        std::vector<int> samples(kSampleColumns * kSampleColumns * levels);
        for (int x = 0; x < kSampleColumns; ++x)
            for (int z = 0; z < kSampleColumns; ++z)
                for (int y = 0; y < levels; ++y)
                    samples[SampleIndex(x, z, y, levels)] =
                        sample(pos.x * 16 - 8 + x * 8, kMinY - 8 + y * 8, pos.z * 16 - 8 + z * 8);
        auto volume = BiomeVolume::Resolve(samples, 42, pos.x, pos.z, kMinY, kHeight);
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = kMinY; y < kMinY + kHeight; y += 3)
                    REQUIRE(volume.IdAt(x, y, z) ==
                            BiomeVolume::ResolvePoint(42, pos.x * 16 + x, y, pos.z * 16 + z, sample));
    }
}

static void CheckNetwork(const ChunkColumn& column, int dimension) {
    std::vector<uint8_t> data;
    column.EncodeNetwork(data, dimension);
    const auto range = RangeOf(dimension);
    size_t offset = 0;
    for (int s = 0; s < range.SectionCount(); ++s) {
        SubChunkData sub;
        size_t used = 0;
        REQUIRE(ChunkCodec::ParseSubChunk(data.data() + offset, data.size() - offset, sub, used));
        offset += used;
    }
    perlin::wire::Reader r(data.data() + offset, data.size() - offset);
    for (int s = 0; s < range.SectionCount(); ++s) {
        uint8_t header;
        REQUIRE(r.ReadByte(header));
        REQUIRE((header & 1) == 1);
        PaletteStorage storage;
        storage.bitsPerBlock = header >> 1;
        if (storage.bitsPerBlock) {
            const int perWord = 32 / storage.bitsPerBlock;
            storage.words.resize((kCells + perWord - 1) / perWord);
            for (auto& word : storage.words)
                REQUIRE(r.ReadLE32(word));
        }
        int32_t count = 1;
        if (storage.bitsPerBlock)
            REQUIRE(r.ReadZigzag32(count));
        REQUIRE(count > 0 && count <= 256);
        storage.palette.resize(count);
        for (auto& id : storage.palette)
            REQUIRE(r.ReadZigzag32(id));
        ChunkCodec::CellIds cells;
        REQUIRE(ChunkCodec::Expand(storage, cells));
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 16; ++y)
                    REQUIRE(cells[CellIndex(x, y, z)] == column.BlockNetBiome(x, range.minY + s * 16 + y, z));
    }
    uint8_t end;
    REQUIRE(r.ReadByte(end) && end == 0);
}

static void BiomeRoundTrip() {
    for (int dim : {kOverworld, kNether, kEnd}) {
        ChunkColumn c;
        const auto range = RangeOf(dim);
        std::array<uint8_t, kCells> values{};
        for (int s = 0; s < range.SectionCount(); ++s) {
            for (int x = 0; x < 16; ++x)
                for (int y = 0; y < 16; ++y)
                    for (int z = 0; z < 16; ++z)
                        values[CellIndex(x, y, z)] =
                            static_cast<uint8_t>(s < 2 ? 24 : ((x + y + z) % 3 ? 24 : 0));
            c.SetBlockBiomes(range.FirstSection() + s, values.data());
        }
        auto copy = c.Clone();
        auto disk = WorldStorage::EncodeBiomeData(dim, c);
        ChunkColumn restored;
        REQUIRE(WorldStorage::DecodeBiomeData(disk, dim, restored));
        for (int y = range.minY; y <= range.MaxY(); ++y)
            for (int x = 0; x < 16; ++x)
                for (int z = 0; z < 16; ++z) {
                    auto id = c.BlockNetBiome(x, y, z);
                    REQUIRE(copy.BlockNetBiome(x, y, z) == id && restored.BlockNetBiome(x, y, z) == id);
                }
        REQUIRE(restored.BlockNetBiome(0, range.minY + 32, 0) !=
                restored.BlockNetBiome(1, range.minY + 32, 0));
        CheckNetwork(restored, dim);
        REQUIRE(
            !WorldStorage::DecodeBiomeData(std::string_view(disk).substr(0, disk.size() - 1), dim, restored));
    }
}

static void SingletonPalette() {
    ChunkColumn c;
    const auto stone = BlockRegistry::Instance().Intern("minecraft:stone");
    c.FillSection(4, stone);
    std::string disk;
    WorldStorage::EncodeSubChunk(c, 4, 0, disk);
    std::array<uint16_t, kCells> cells{}, liquid{};
    uint16_t uniform = 0;
    bool isUniform = false, hasLiquid = false;
    REQUIRE(WorldStorage::DecodeSubChunk(disk, cells.data(), uniform, isUniform) && isUniform &&
            uniform == stone);
    // BDS singleton format without an explicit palette count.
    disk.erase(4, 4);
    REQUIRE(WorldStorage::DecodeSubChunk(disk, cells.data(), uniform, isUniform) && isUniform &&
            uniform == stone);
    c.SetLiquid(0, 0, 0, BlockRegistry::Instance().Intern("minecraft:water", {{"liquid_depth", int32_t(0)}}));
    WorldStorage::EncodeSubChunk(c, 4, 0, disk);
    REQUIRE(WorldStorage::DecodeSubChunk(disk, cells.data(), uniform, isUniform, liquid.data(), &hasLiquid) &&
            hasLiquid);
    REQUIRE(!WorldStorage::DecodeSubChunk(std::string_view(disk).substr(0, disk.size() - 1), cells.data(),
                                          uniform, isUniform, liquid.data(), &hasLiquid));
}

int main() {
    BiomePointQueries();
    BiomeRoundTrip();
    SingletonPalette();
    std::puts("bedrock_chunk_fidelity_test passed");
}
