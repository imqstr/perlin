#include "world/level/end/EndGen.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include <array>
#include <cstdio>
#include <filesystem>

// The ten bedrock caps, captured from fresh BDS 1.26.66.1 worlds via Script API.
int main(int argc, char** argv) {
    constexpr std::array<int, 10> x{42, 33, 12, -12, -33, -42, -33, -12, 12, 33};
    constexpr std::array<int, 10> z{0, 24, 39, 39, 24, 0, -24, -39, -39, -24};
    constexpr std::array<int, 10> h42{103, 76, 82, 94, 97, 100, 79, 88, 85, 91};
    constexpr std::array<int, 10> h1{85, 91, 82, 97, 76, 100, 94, 88, 79, 103};
    for (int seed : {42, 1}) {
        const auto& expected = seed == 42 ? h42 : h1;
        const auto& spikes = perlin::server::theend::Spikes(seed);
        if (spikes.size() != 10)
            return 1;
        for (size_t i = 0; i < 10; ++i) {
            const auto& s = spikes[i];
            if (s.x != x[i] || s.z != z[i] || s.height != expected[i]) {
                std::fprintf(stderr, "seed %d pillar %zu: expected %d,%d,%d got %d,%d,%d\n", seed, i, x[i],
                             expected[i], z[i], s.x, s.height, s.z);
                return 2;
            }
        }
    }
    const std::filesystem::path data = argc > 1 ? argv[1] : "data";
    auto& catalog = perlin::server::BlockCatalog::Instance();
    std::string error;
    if (!catalog.Load((data / "blocks/block_states.json").string(),
                      (data / "blocks/block_destroy.tsv").string(), error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 3;
    }
    // These two fresh BDS captures include the complete cage, the cap and their permutations.
    for (const int seed : {1, 42}) {
        const int zCenter = seed == 1 ? -39 : 39;
        const int height = seed == 1 ? 79 : 82;
        perlin::server::ChunkColumn column;
        perlin::server::theend::PlaceSpikes(seed, 0, zCenter >> 4, column);
        const auto state = [&](int dx, int dy, int dz) {
            return catalog.StateText(column.Get(12 + dx, height + dy, (zCenter + dz) & 15));
        };
        if (state(0, 0, 0) != "minecraft:bedrock[infiniburn_bit=true]" ||
            state(0, 3, 0) !=
                "minecraft:iron_bars[minecraft:connection_east=true,minecraft:connection_north=true,minecraft:connection_south=true,minecraft:connection_west=true]" ||
            state(-2, 1, -2) !=
                "minecraft:iron_bars[minecraft:connection_east=true,minecraft:connection_north=false,minecraft:connection_south=true,minecraft:connection_west=false]" ||
            state(2, 1, 0) !=
                "minecraft:iron_bars[minecraft:connection_east=false,minecraft:connection_north=true,minecraft:connection_south=true,minecraft:connection_west=false]") {
            std::fprintf(stderr, "incorrect cap or cage permutation for seed %d\n", seed);
            return 4;
        }
    }
    std::puts("bedrock_end_pillar_test: 20 centers/heights and both BDS cage samples passed");
}
