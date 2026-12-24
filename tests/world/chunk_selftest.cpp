#include "protocol/Packets.hpp"
#include "util/VarInt.hpp"
#include "world/level/chunk/ChunkCodec.hpp"

#include <gtest/gtest.h>
#include <random>

using namespace perlin;
using namespace perlin::proto;

namespace {
    template <class P> static bool Decode(const uint8_t* data, size_t size, P& packet) {
        perlin::net::ReadStream stream(data, size);
        return Read(stream, packet);
    }

    void WriteSubChunk(std::vector<uint8_t>& out, int y, const ChunkCodec::CellIds& cells) {
        out.insert(out.end(), {9, 1, static_cast<uint8_t>(y)});
        ChunkCodec::WriteStorage(out, cells);
    }

    ChunkCodec::CellIds MakeCells(int distinct, uint32_t seed) {
        std::mt19937 rng(seed);
        std::vector<int32_t> vals;
        vals.reserve(distinct);
        for (int i = 0; i < distinct; i++)
            vals.push_back((int32_t)rng());
        ChunkCodec::CellIds c;
        for (auto& v : c)
            v = vals[rng() % vals.size()];
        return c;
    }
}

TEST(ChunkCodec, ParsesColumnsWithBiomes) {
    ChunkCodec::CellIds first, second;
    first.fill(5);
    second.fill(19);
    std::vector<uint8_t> column;
    WriteSubChunk(column, -4, first);
    const size_t firstSize = column.size();
    WriteSubChunk(column, -3, second);
    std::vector<std::pair<int, SubChunkData>> parsed;
    size_t consumed = 0;
    EXPECT_TRUE(ChunkCodec::ParseColumn(column.data(), column.size(), 2, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 2);
    EXPECT_EQ(consumed, column.size());
    EXPECT_EQ(parsed[0].first, -4);
    EXPECT_EQ(parsed[1].first, -3);
    ChunkCodec::CellIds expanded;
    EXPECT_TRUE(ChunkCodec::Expand(parsed[1].second.storages[0], expanded));
    EXPECT_EQ(expanded, second);

    EXPECT_TRUE(ChunkCodec::ParseColumn(column.data(), firstSize, 2, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 1);
    EXPECT_EQ(parsed[0].first, -4);
    EXPECT_EQ(consumed, firstSize);

    for (size_t cut = firstSize + 1; cut < column.size(); ++cut) {
        EXPECT_FALSE(ChunkCodec::ParseColumn(column.data(), cut, 2, -4, 24, parsed, consumed));
        EXPECT_TRUE(parsed.empty());
        EXPECT_EQ(consumed, 0);
    }

    std::vector<uint8_t> duplicate;
    WriteSubChunk(duplicate, -4, first);
    WriteSubChunk(duplicate, -4, second);
    EXPECT_TRUE(ChunkCodec::ParseColumn(duplicate.data(), duplicate.size(), 2, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 1);
    EXPECT_EQ(parsed[0].first, -4);
    EXPECT_EQ(consumed, duplicate.size());

    EXPECT_TRUE(ChunkCodec::ParseColumn(column.data(), column.size(), 25, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 2);
    EXPECT_TRUE(ChunkCodec::ParseColumn(column.data(), column.size(), 2, 0, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 2);

    std::vector<uint8_t> biomes = {0x01, 0x00};
    biomes.insert(biomes.end(), 23, 0xff);
    biomes.push_back(0x00);
    std::vector<uint8_t> withBiomes = column;
    withBiomes.insert(withBiomes.end(), biomes.begin(), biomes.end());
    EXPECT_TRUE(ChunkCodec::ParseColumn(withBiomes.data(), withBiomes.size(), 2, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 2);
    EXPECT_EQ(consumed, column.size());
    EXPECT_TRUE(ChunkCodec::ParseColumn(biomes.data(), biomes.size(), 0, -4, 24, parsed, consumed));
    EXPECT_TRUE(parsed.empty());
    EXPECT_EQ(consumed, 0);
    std::vector<uint8_t> wideBiome = column;
    wideBiome.push_back(0x09);
    wideBiome.insert(wideBiome.end(), 512 * 4, 0x00);
    wideBiome.push_back(0x02);
    wideBiome.push_back(0x00);
    EXPECT_TRUE(ChunkCodec::ParseColumn(wideBiome.data(), wideBiome.size(), 2, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 2);
    EXPECT_EQ(consumed, column.size());

    std::vector<uint8_t> empty = {9, 0, 0xfc};
    empty.insert(empty.end(), column.begin() + static_cast<std::ptrdiff_t>(firstSize), column.end());
    EXPECT_TRUE(ChunkCodec::ParseColumn(empty.data(), empty.size(), 2, -4, 24, parsed, consumed));
    ASSERT_EQ(parsed.size(), 2);
    EXPECT_EQ(parsed[1].first, -3);
    EXPECT_EQ(consumed, empty.size());

    EXPECT_TRUE(ChunkCodec::ParseColumn(withBiomes.data(), withBiomes.size(), 1, -4, 24, parsed, consumed));
    EXPECT_EQ(parsed.size(), 2);
    EXPECT_EQ(consumed, column.size());

    EXPECT_FALSE(ChunkCodec::ParseColumn(nullptr, 0, 2, -4, 24, parsed, consumed));
    EXPECT_TRUE(ChunkCodec::ParseColumn(nullptr, 0, 0, -4, 24, parsed, consumed));
    EXPECT_TRUE(parsed.empty());
    EXPECT_EQ(consumed, 0);
}

TEST(ChunkCodec, EveryPaletteSizeRoundTrips) {
    for (int distinct : {1, 2, 3, 4, 5, 9, 17, 40, 65, 200, 300}) {
        auto cells = MakeCells(distinct, 1000 + distinct);
        std::vector<uint8_t> buf;
        WriteSubChunk(buf, -4, cells);
        buf.push_back(0xAB);
        SubChunkData sc;
        size_t used = 0;
        const char* err = nullptr;
        EXPECT_TRUE(ChunkCodec::ParseSubChunk(buf.data(), buf.size(), sc, used, &err));
        EXPECT_EQ(used, buf.size() - 1);
        EXPECT_EQ(sc.version, 9);
        EXPECT_TRUE(sc.hasYIndex);
        EXPECT_EQ(sc.yIndex, -4);
        ASSERT_EQ(sc.storages.size(), 1);
        ChunkCodec::CellIds back;
        EXPECT_TRUE(ChunkCodec::Expand(sc.storages[0], back));
        EXPECT_EQ(back, cells);
    }
}

TEST(ChunkCodec, PackedWordCounts) {
    for (auto [distinct, words] : {std::pair{5, 410}, {20, 683}, {40, 820}}) {
        auto cells = MakeCells(distinct, 7 + distinct);
        std::vector<uint8_t> b;
        ChunkCodec::WriteStorage(b, cells);
        PaletteStorage st;
        wire::Reader r(b.data(), b.size());
        SubChunkData sc;
        size_t used;
        std::vector<uint8_t> sub = {9, 1, 0};
        sub.insert(sub.end(), b.begin(), b.end());
        EXPECT_TRUE(ChunkCodec::ParseSubChunk(sub.data(), sub.size(), sc, used));
        EXPECT_EQ((int)sc.storages[0].words.size(), words);
    }
}

TEST(ChunkCodec, RejectsTruncatedSections) {
    auto cells = MakeCells(30, 5);
    std::vector<uint8_t> buf;
    WriteSubChunk(buf, 0, cells);
    for (size_t cut = 0; cut + 1 < buf.size(); cut += 37) {
        SubChunkData sc;
        size_t used;
        EXPECT_FALSE(ChunkCodec::ParseSubChunk(buf.data(), cut, sc, used));
    }
}

TEST(ChunkCodec, CellOrder) {
    ChunkCodec::CellIds c;
    c.fill(0);
    c[1 * 256 + 2 * 16 + 3] = 77;
    std::vector<uint8_t> b;
    WriteSubChunk(b, 0, c);
    SubChunkData sc;
    size_t used;
    ChunkCodec::ParseSubChunk(b.data(), b.size(), sc, used);
    ChunkCodec::CellIds back;
    ChunkCodec::Expand(sc.storages[0], back);
    EXPECT_EQ(back[291], 77);
    EXPECT_EQ(back[0], 0);
}

TEST(ChunkCodec, LevelChunkPacket) {
    std::vector<uint8_t> b;
    wire::WriteZigzag32(b, -3);
    wire::WriteZigzag32(b, 12);
    wire::WriteZigzag32(b, 0);
    wire::WriteVarUint32(b, 2);
    b.push_back(0);
    b.push_back(0);
    wire::WriteVarUint32(b, 0);
    std::vector<uint8_t> payload = {1, 2, 3};
    wire::WriteVarUint32(b, (uint32_t)payload.size());
    b.insert(b.end(), payload.begin(), payload.end());
    b.push_back(0);
    LevelChunkPacket p;
    EXPECT_TRUE(Decode(b.data(), b.size(), p));
    EXPECT_EQ(p.x, -3);
    EXPECT_EQ(p.z, 12);
    EXPECT_EQ(p.dimension, 0);
    EXPECT_EQ(p.subChunkCount, 2);
    EXPECT_FALSE(p.highestSubchunkCount.has_value());
    EXPECT_EQ(p.payload, payload);
    EXPECT_FALSE(p.cacheEnabled);
}

TEST(ChunkCodec, LevelChunkWithoutSections) {
    std::vector<uint8_t> b;
    wire::WriteZigzag32(b, 5);
    wire::WriteZigzag32(b, -6);
    wire::WriteZigzag32(b, 0);
    wire::WriteVarUint32(b, 0);
    b.push_back(1);
    wire::WriteZigzag32(b, 9);
    b.push_back(0);
    wire::WriteVarUint32(b, 0);
    wire::WriteVarUint32(b, 0);
    b.push_back(0);
    LevelChunkPacket p;
    EXPECT_TRUE(Decode(b.data(), b.size(), p));
    ASSERT_TRUE(p.highestSubchunkCount.has_value());
    EXPECT_EQ(*p.highestSubchunkCount, 9);
}

TEST(ChunkCodec, LevelChunkWithBlobs) {
    std::vector<uint8_t> b;
    wire::WriteZigzag32(b, 0);
    wire::WriteZigzag32(b, 0);
    wire::WriteZigzag32(b, 0);
    wire::WriteVarUint32(b, 0);
    b.push_back(1);
    wire::WriteZigzag32(b, -1);
    b.push_back(1);
    wire::WriteVarUint32(b, 2);
    for (int i = 0; i < 4; i++)
        wire::WriteLE32(b, (uint32_t)(i + 1));
    wire::WriteVarUint32(b, 0);
    b.push_back(0);
    LevelChunkPacket p;
    EXPECT_TRUE(Decode(b.data(), b.size(), p));
    ASSERT_TRUE(p.highestSubchunkCount.has_value());
    EXPECT_EQ(*p.highestSubchunkCount, -1);
    EXPECT_TRUE(p.cacheEnabled);
    ASSERT_EQ(p.blobs.size(), 2);
    EXPECT_EQ(p.blobs[0], (1ull | (2ull << 32)));
}

TEST(ChunkCodec, SubchunkPacket) {
    auto cells = MakeCells(12, 99);
    std::vector<uint8_t> sub;
    WriteSubChunk(sub, 3, cells);
    SubchunkPacket p;
    p.dimension = 0;
    p.origin = {4, 0, -2};
    SubChunkEntryEntry e0;
    e0.dx = 0;
    e0.dy = 5;
    e0.dz = 0;
    e0.result = SubChunkEntryEntryResult::Success;
    e0.payload = sub;
    e0.heightmapType = HeightMapDataType::HasData;
    std::array<std::vector<int8_t>, 16> hm;
    for (auto& row : hm)
        row.assign(16, 7);
    e0.heightmap = hm;
    e0.renderHeightmapType = HeightMapDataType::NoData;
    SubChunkEntryEntry e1;
    e1.dy = 6;
    e1.result = SubChunkEntryEntryResult::SuccessAllAir;
    e1.heightmapType = HeightMapDataType::NoData;
    e1.renderHeightmapType = HeightMapDataType::NoData;
    p.entries = {e0, e1};
    SubchunkPacket q;
    auto bytes = perlin::net::Encode(p);
    EXPECT_TRUE(Decode(bytes.data(), bytes.size(), q));
    EXPECT_EQ(q.origin.x, 4);
    EXPECT_EQ(q.origin.z, -2);
    ASSERT_EQ(q.entries.size(), 2);
    EXPECT_EQ(q.entries[0].dy, 5);
    EXPECT_EQ(q.entries[0].result, SubChunkEntryEntryResult::Success);
    ASSERT_TRUE(q.entries[0].payload);
    EXPECT_EQ(*q.entries[0].payload, sub);
    ASSERT_TRUE(q.entries[0].heightmap);
    EXPECT_EQ((*q.entries[0].heightmap)[3].size(), 16);
    EXPECT_EQ(q.entries[1].result, SubChunkEntryEntryResult::SuccessAllAir);
}

TEST(ChunkCodec, SubchunkRequest) {
    SubchunkRequestPacket req;
    req.dimension = 0;
    req.origin = {-3, 0, 7};
    req.requests.push_back({0, -4, 0});
    auto bytes = perlin::net::Encode(req);
    wire::Reader r(bytes.data(), bytes.size());
    int32_t d;
    uint32_t n, x, y, z;
    int8_t a, bb, c;
    EXPECT_TRUE(r.ReadZigzag32(d));
    EXPECT_TRUE(r.ReadVarUint32(n));
    EXPECT_TRUE(r.ReadInt8(a));
    EXPECT_TRUE(r.ReadInt8(bb));
    EXPECT_TRUE(r.ReadInt8(c));
    EXPECT_TRUE(r.ReadLE32(x));
    EXPECT_TRUE(r.ReadLE32(y));
    EXPECT_TRUE(r.ReadLE32(z));
    EXPECT_EQ(d, 0);
    EXPECT_EQ(n, 1);
    EXPECT_EQ(a, 0);
    EXPECT_EQ(bb, -4);
    EXPECT_EQ(c, 0);
    EXPECT_EQ((int32_t)x, -3);
    EXPECT_EQ(y, 0);
    EXPECT_EQ(z, 7);
    EXPECT_EQ(r.Remaining(), 0);
}

TEST(ChunkCodec, DimensionsHaveTheirHeight) {
    ChunkCodec::SetDimension(0, 0, 256);
    ChunkCodec::SetDimension(1, -32, 160);
    EXPECT_EQ(ChunkCodec::Dimension(0).minY, 0);
    EXPECT_EQ(ChunkCodec::Dimension(0).SectionCount(), 16);
    EXPECT_EQ(ChunkCodec::Dimension(3).minY, -64);
    ChunkCodec::SetDimension(3, -32, 128);
    EXPECT_EQ(ChunkCodec::Dimension(3).SectionCount(), 8);
    EXPECT_EQ(ChunkCodec::Dimension(0).SectionCount(), 16);
    ChunkCodec::ResetDimensions();
    EXPECT_EQ(ChunkCodec::Dimension(3).SectionCount(), 24);
    EXPECT_EQ(ChunkCodec::Dimension(0).minY, -64);
    EXPECT_EQ(ChunkCodec::Dimension(0).SectionCount(), 24);
    EXPECT_EQ(ChunkCodec::Dimension(1).minY, 0);
    EXPECT_EQ(ChunkCodec::Dimension(1).SectionCount(), 8);
    EXPECT_EQ(ChunkCodec::Dimension(2).minY, 0);
    EXPECT_EQ(ChunkCodec::Dimension(2).SectionCount(), 16);
}
