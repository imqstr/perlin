#include "world/level/levelgen/nether/NetherNoise.hpp"
#include "world/level/levelgen/nether/NetherSurface.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <thread>
#include <tuple>
#include <vector>

using namespace perlin::server::nether;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                 \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)

namespace {
    uint64_t HashThickness(const std::array<uint8_t, 256>& values) {
        uint64_t hash = 14695981039346656037ull;
        for (auto v : values)
            hash = (hash ^ v) * 1099511628211ull;
        return hash;
    }
    constexpr int kSize = 16 * 16 * 128;
    using Densities = std::vector<float>;
    std::span<float, kSize> All(Densities& values) {
        return std::span<float, kSize>(values);
    }
    BedrockLayers NetherBedrock(int chunkX, int chunkZ) {
        auto random = ChunkRandom(chunkX, chunkZ);
        return DrawBedrock(random);
    }
}

int main() {
    // Hashes from both independent BDS seed-1 and seed-42 origin fixtures, not
    // from the implementation. All 512 thicknesses agree between the fixtures.
    const auto layers = NetherBedrock(0, 0);
    CHECK(HashThickness(layers.floor) == 0x91328382ccdf4930ull);
    CHECK(HashThickness(layers.roof) == 0xc1230b1a9c72b5f2ull);
    // Independent, non-origin captures detect the coordinate seed error that
    // the origin-only regression could not catch.
    for (const auto& [cx, cz, floor, roof] :
         std::array{std::tuple{3, -2, 0xf1139df823daf863ull, 0x47308670067c367cull},
                    std::tuple{5, 4, 0xce67492879909853ull, 0xe1c7f221a58dba2bull},
                    std::tuple{-4, 5, 0x7a0c30299c90ab8cull, 0x99036c818d30662full}}) {
        const auto l = NetherBedrock(cx, cz);
        CHECK(HashThickness(l.floor) == floor);
        CHECK(HashThickness(l.roof) == roof);
    }
    for (int cx : {-123, -1, 0, 1, 19})
        for (int cz : {-34, 0, 7}) {
            const auto l = NetherBedrock(cx, cz), repeat = NetherBedrock(cx, cz);
            CHECK(l.floor == repeat.floor && l.roof == repeat.roof);
            CHECK(std::all_of(l.floor.begin(), l.floor.end(), [](auto v) {
                return v >= 2 && v <= 5;
            }));
            CHECK(std::all_of(l.roof.begin(), l.roof.end(), [](auto v) {
                return v >= 1 && v <= 5;
            }));
        }
    CHECK(NetherBedrock(-1, 0).floor != layers.floor);
    Density a(1), b(42);
    Densities first(kSize), second(kSize), repeat(kSize);
    a.Fill(-1, 2, All(first));
    b.Fill(-1, 2, All(second));
    CHECK(first != second);
    CHECK(std::all_of(first.begin(), first.end(), [](float v) {
        return std::isfinite(v);
    }));
    CHECK(std::any_of(first.begin(), first.end(), [](float v) {
        return v < 0.0f;
    }));
    CHECK(std::any_of(first.begin(), first.end(), [](float v) {
        return v > 0.0f;
    }));
    std::thread other([&] {
        a.Fill(-1, 2, All(repeat));
    });
    other.join();
    CHECK(first == repeat);
    a.Fill(0, 0, All(repeat));
    CHECK(first != repeat);
    // Synthetic columns exercise the exact production surface writers without
    // requiring the behavior pack or a generated world. Distinct sentinel IDs
    // represent foundation, lava, nylium, basalt and blackstone respectively.
    constexpr uint16_t air = 0, rock = 1, lava = 2, nylium = 3, basalt = 4, blackstone = 5;
    std::array<uint16_t, 128> substrate{}, decorated{};
    substrate.fill(rock);
    std::fill(substrate.begin() + 20, substrate.begin() + 30, lava);
    std::fill(substrate.begin() + 60, substrate.begin() + 70, air);
    decorated.fill(blackstone);
    ApplyForestSurface(substrate, decorated, rock, lava, nylium, 3);
    for (int y = 0; y < 128; ++y) {
        const uint16_t expected = (y == 19 || y == 59 || y == 124) ? nylium : substrate[y];
        CHECK(decorated[y] == expected);
    }
    ApplyForestSurface(substrate, decorated, rock, lava, rock, 5);
    CHECK(decorated == substrate);
    constexpr uint16_t gravel = 6;
    decorated.fill(blackstone);
    ApplyCappedSurface(substrate, decorated, rock, blackstone, basalt, 2, 3, true, gravel, 20);
    for (int y = 0; y < 128; ++y) {
        const uint16_t expected = (y == 18 || y == 19)                             ? gravel
                                  : (y == 58 || y == 59)                           ? blackstone
                                  : ((y >= 30 && y <= 32) || (y >= 70 && y <= 72)) ? basalt
                                                                                   : substrate[y];
        CHECK(decorated[y] == expected);
    }
    ApplyCappedSurface(substrate, decorated, rock, blackstone, basalt, 0, 0, false, gravel, 20);
    CHECK(decorated == substrate);
    std::puts(
        "bedrock_nether_density_test: reference bedrock hashes, seed/coordinate determinism and native surface column checks passed");
    return 0;
}
