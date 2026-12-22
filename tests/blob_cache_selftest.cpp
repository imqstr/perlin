#include "TempDirectory.hpp"
#include "client/systems/multiplayer/BlobCache.hpp"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace perlin;

static int fails = 0;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                               \
            fails++;                                                                                         \
        }                                                                                                    \
    } while (0)

static std::vector<uint8_t> Bytes(size_t n, uint8_t seed) {
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; i++)
        v[i] = static_cast<uint8_t>(seed + i * 7);
    return v;
}

static void CheckRecordFormat(const std::string& path) {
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
    CHECK(input.read(reinterpret_cast<char*>(actual.data()), actual.size()));
    CHECK(actual == expected);
    CHECK(input.peek() == std::char_traits<char>::eof());
}

int main() {
    const test::TempDirectory temporary;
    CheckRecordFormat((temporary.Path() / "format.bin").string());
    const auto dir = temporary.Path() / "cache";
    const std::string path = (dir / "blobs.bin").string();
    const auto a = Bytes(300, 1), b = Bytes(4096, 9);

    {
        BlobCache cache(path);
        CHECK(cache.Usable());
        std::vector<uint8_t> out;
        CHECK(!cache.Get(1, out));
        cache.Put(1, a.data(), a.size());
        cache.Put(2, b.data(), b.size());
        cache.Put(1, b.data(), b.size());
        CHECK(cache.Get(1, out) && out == a);
        CHECK(cache.Get(2, out) && out == b);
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
        CHECK(cache.Get(1, out) && out == a);
        CHECK(cache.Get(2, out) && out == b);
        CHECK(!cache.Get(3, out));
        CHECK(std::filesystem::file_size(path) == intact);
        const auto c = Bytes(50, 4);
        cache.Put(3, c.data(), c.size());
        CHECK(cache.Get(3, out) && out == c);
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
        CHECK(!cache.Get(1, out));
    }

    {
        BlobCache off("");
        std::vector<uint8_t> out;
        CHECK(!off.Usable());
        off.Put(1, a.data(), a.size());
        CHECK(!off.Get(1, out));
    }

    if (fails)
        printf("%d failures\n", fails);
    else
        printf("blob_cache_selftest ok\n");
    return fails ? 1 : 0;
}
