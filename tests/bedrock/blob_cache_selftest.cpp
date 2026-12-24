#include "../support/TempDirectory.hpp"
#include "client/systems/multiplayer/BlobCache.hpp"

#include <gtest/gtest.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace perlin;

namespace {
    std::vector<uint8_t> Bytes(size_t n, uint8_t seed) {
        std::vector<uint8_t> v(n);
        for (size_t i = 0; i < n; i++)
            v[i] = static_cast<uint8_t>(seed + i * 7);
        return v;
    }

    void CheckRecordFormat(const std::string& path) {
        constexpr uint64_t hash = 0x0123456789abcdefULL;
        constexpr std::array<uint8_t, 3> payload{0x01, 0x80, 0xff};
        {
            BlobCache cache(path);
            cache.Put(hash, payload.data(), payload.size());
        }

        // PBLOBS01 stores the hash, length and FNV-1a checksum in little-endian order.
        constexpr std::array<uint8_t, 27> expected{
            'P',  'B',  'L', 'O', 'B', 'S', '0',  '1',  0xef, 0xcd, 0xab, 0x89, 0x67, 0x45,
            0x23, 0x01, 3,   0,   0,   0,   0x81, 0xd3, 0x8b, 0x41, 0x01, 0x80, 0xff,
        };
        std::ifstream input(path, std::ios::binary);
        std::array<uint8_t, expected.size()> actual{};
        EXPECT_TRUE(input.read(reinterpret_cast<char*>(actual.data()), actual.size()));
        EXPECT_EQ(actual, expected);
        EXPECT_EQ(input.peek(), std::char_traits<char>::eof());
    }
}

TEST(BlobCache, RecordFormat) {
    const test::TempDirectory temporary;
    CheckRecordFormat((temporary.Path() / "format.bin").string());
}

TEST(BlobCache, SurvivesRestartsAndDamage) {
    const test::TempDirectory temporary;
    const auto dir = temporary.Path() / "cache";
    const std::string path = (dir / "blobs.bin").string();
    const auto a = Bytes(300, 1), b = Bytes(4096, 9);

    {
        BlobCache cache(path);
        EXPECT_TRUE(cache.Usable());
        std::vector<uint8_t> out;
        EXPECT_FALSE(cache.Get(1, out));
        cache.Put(1, a.data(), a.size());
        cache.Put(2, b.data(), b.size());
        cache.Put(1, b.data(), b.size());
        EXPECT_TRUE(cache.Get(1, out));
        EXPECT_EQ(out, a);
        EXPECT_TRUE(cache.Get(2, out));
        EXPECT_EQ(out, b);
        cache.Flush();
    }

    const auto intact = std::filesystem::file_size(path);
    {
        std::ofstream torn(path, std::ios::binary | std::ios::app);
        const char half[10] = {3, 0, 0, 0, 0, 0, 0, 0, 100, 0};
        torn.write(half, sizeof(half));
    }
    {
        BlobCache cache(path);
        std::vector<uint8_t> out;
        EXPECT_TRUE(cache.Get(1, out));
        EXPECT_EQ(out, a);
        EXPECT_TRUE(cache.Get(2, out));
        EXPECT_EQ(out, b);
        EXPECT_FALSE(cache.Get(3, out));
        EXPECT_EQ(std::filesystem::file_size(path), intact);
        const auto c = Bytes(50, 4);
        cache.Put(3, c.data(), c.size());
        EXPECT_TRUE(cache.Get(3, out));
        EXPECT_EQ(out, c);
    }

    {
        std::fstream f(path, std::ios::in | std::ios::out | std::ios::binary);
        constexpr int magicBytes = 8;
        constexpr int recordHeaderBytes = 16;
        f.seekp(magicBytes + recordHeaderBytes + 10);
        f.put(static_cast<char>(0x5A));
    }
    {
        BlobCache cache(path);
        std::vector<uint8_t> out;
        EXPECT_FALSE(cache.Get(1, out));
        EXPECT_TRUE(cache.Get(2, out)) << "a damaged blob does not take the others with it";
        EXPECT_EQ(out, b);
        cache.Put(1, a.data(), a.size());
    }
    {
        BlobCache cache(path);
        std::vector<uint8_t> out;
        EXPECT_TRUE(cache.Get(1, out)) << "the blob that was stored again replaces the damaged one";
        EXPECT_EQ(out, a);
    }
}

TEST(BlobCache, WorksWithoutAFile) {
    const auto a = Bytes(300, 1), b = Bytes(4096, 9);
    BlobCache off("");
    std::vector<uint8_t> out;
    EXPECT_FALSE(off.Usable());
    off.Put(1, a.data(), a.size());
    EXPECT_FALSE(off.Get(1, out));
}
