#include "world/level/levelgen/end/EndDensity.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <thread>
#include <tuple>
#include <vector>

using namespace perlin::server::theend;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                 \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)

constexpr int count = 16 * 16 * 128;

static void Fill(const Density& density, int cx, int cz, std::vector<float>& out) {
    density.Fill(cx, cz, density.Islands(cx, cz, cx + 1, cz + 1), std::span<float, count>(out));
}

int main() {
    Density a(42), b(314159);
    std::vector<float> first(count), second(count), repeat(count);
    Fill(a, 0, 0, first);
    CHECK(std::all_of(first.begin(), first.end(), [](float v) {
        return std::isfinite(v);
    }));
    CHECK(std::count_if(first.begin(), first.end(), [](float v) {
              return v > 0;
          }) > 10000);
    Fill(a, 64, 64, second);
    // Actual BDS seed-42 fixture at the island/void gap is entirely air.
    CHECK(std::none_of(second.begin(), second.end(), [](float v) {
        return v > 0;
    }));
    // Actual BDS seed-314159 outer island contains over 10,000 solid cells.
    Fill(b, 80, 40, second);
    CHECK(std::count_if(second.begin(), second.end(), [](float v) {
              return v > 0;
          }) > 9000);
    std::thread thread([&] {
        Fill(b, 80, 40, repeat);
    });
    thread.join();
    CHECK(second == repeat);
    Fill(a, -88, 20, repeat);
    CHECK(std::all_of(repeat.begin(), repeat.end(), [](float v) {
        return std::isfinite(v);
    }));
    // Far-world coordinates must not cause undefined permutation indices.
    Fill(a, 1874999, -1874999, repeat);
    CHECK(std::all_of(repeat.begin(), repeat.end(), [](float v) {
        return std::isfinite(v);
    }));
    // FNV-1a hashes of the air/end-stone masks from nine complete BDS
    // references with no other block IDs in y=0..127. Hash x,z,y order.
    // Unlike the old density magnitude checks, these detect a single moved cell.
    for (const auto& [seed, cx, cz, expected] : std::array{
             std::tuple{17, 0, 0, 0xf1693ef8f728404dull}, std::tuple{1, -84, 65, 0x7b03f508c1184562ull},
             std::tuple{1, 0, 0, 0x3a1f6612cef5fa1ull}, std::tuple{1, 110, -25, 0x8f6955bf94ec2325ull},
             std::tuple{42, -100, 0, 0x9dc0c6fb2f8b9d25ull}, std::tuple{42, 0, 0, 0xc5a0ec878b1f9bd9ull},
             std::tuple{42, 100, 0, 0x43878b3b1d8d395ull}, std::tuple{42, 64, 64, 0x8f6955bf94ec2325ull},
             std::tuple{7, 72, -49, 0xcf81cb1b6a2c5eull}}) {
        Density native(seed);
        Fill(native, cx, cz, repeat);
        uint64_t hash = 14695981039346656037ull;
        for (float v : repeat)
            hash = (hash ^ uint64_t(v > 0)) * 1099511628211ull;
        CHECK(hash == expected);
    }
    std::puts(
        "bedrock_end_density_test: nine exact reference occupancy hashes, central/outer islands, void and parallel determinism passed");
    return 0;
}
