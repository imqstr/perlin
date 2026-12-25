#include "world/level/levelgen/nether/NetherFeatures.hpp"
#include "world/level/levelgen/nether/NetherView.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include <algorithm>
#include <filesystem>
#include <cstdlib>
#include <array>
#include <cstdio>
#include <vector>

using namespace perlin::server::nether;
using F = ScatterKind;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                 \
            return 1;                                                                                        \
        }                                                                                                    \
    } while (0)
struct Origin {
    F kind;
    int x, y, z, size;
    bool operator==(const Origin&) const = default;
};

// Direct BDS 1.26.66.1 runtime observations, seed 1. Only feature
// coordinates, feature type and vein size are retained. A few calls in the
// concurrent trace were not observed; compare the observed subsequence.
constexpr std::array<Origin, 72> origin = {{
    {F::OpenSpring, 13, 63, 20, 0},    {F::OpenSpring, 16, 107, 17, 0},   {F::OpenSpring, 19, 105, 23, 0},
    {F::OpenSpring, 8, 12, 9, 0},      {F::OpenSpring, 20, 27, 21, 0},    {F::OpenSpring, 20, 106, 17, 0},
    {F::OpenSpring, 10, 80, 22, 0},    {F::OpenSpring, 13, 30, 12, 0},    {F::Fire, 18, 96, 21, 0},
    {F::Glowstone, 14, 91, 14, 0},     {F::Glowstone, 20, 12, 16, 0},     {F::Glowstone, 19, 26, 20, 0},
    {F::Glowstone, 15, 87, 15, 0},     {F::Glowstone, 21, 43, 20, 0},     {F::Glowstone, 15, 30, 21, 0},
    {F::Glowstone, 20, 95, 19, 0},     {F::Glowstone, 10, 72, 12, 0},     {F::Glowstone, 18, 94, 23, 0},
    {F::Glowstone, 22, 62, 8, 0},      {F::BrownMushroom, 11, 12, 20, 0}, {F::RedMushroom, 17, 125, 9, 0},
    {F::Gold, 1, 35, 14, 10},          {F::Gold, 15, 30, 9, 10},          {F::Gold, 1, 76, 9, 10},
    {F::Gold, 4, 95, 1, 10},           {F::Gold, 5, 41, 3, 10},           {F::Gold, 14, 47, 13, 10},
    {F::Gold, 1, 73, 4, 10},           {F::Gold, 4, 68, 14, 10},          {F::Gold, 15, 24, 6, 10},
    {F::Gold, 1, 82, 10, 10},          {F::Quartz, 7, 41, 15, 14},        {F::Quartz, 1, 110, 5, 14},
    {F::Quartz, 5, 90, 1, 14},         {F::Quartz, 13, 113, 12, 14},      {F::Quartz, 15, 31, 2, 14},
    {F::Quartz, 6, 27, 0, 14},         {F::Quartz, 7, 102, 9, 14},        {F::Quartz, 1, 55, 10, 14},
    {F::Quartz, 6, 95, 8, 14},         {F::Quartz, 2, 79, 13, 14},        {F::Quartz, 10, 50, 3, 14},
    {F::Quartz, 2, 22, 2, 14},         {F::ClosedSpring, 5, 61, 7, 0},    {F::ClosedSpring, 6, 90, 11, 0},
    {F::ClosedSpring, 13, 37, 13, 0},  {F::ClosedSpring, 9, 51, 2, 0},    {F::ClosedSpring, 1, 13, 5, 0},
    {F::ClosedSpring, 11, 73, 2, 0},   {F::ClosedSpring, 10, 68, 14, 0},  {F::ClosedSpring, 11, 40, 9, 0},
    {F::ClosedSpring, 15, 24, 11, 0},  {F::ClosedSpring, 13, 80, 12, 0},  {F::ClosedSpring, 10, 80, 2, 0},
    {F::ClosedSpring, 0, 19, 3, 0},    {F::ClosedSpring, 4, 116, 15, 0},  {F::ClosedSpring, 10, 57, 7, 0},
    {F::ClosedSpring, 14, 109, 15, 0}, {F::ClosedSpring, 14, 98, 13, 0},  {F::Magma, 3, 35, 6, 28},
    {F::Magma, 12, 23, 0, 28},         {F::Magma, 4, 26, 11, 28},         {F::Magma, 1, 23, 12, 28},
    {F::Magma, 12, 29, 1, 28},         {F::Magma, 3, 36, 11, 28},         {F::Magma, 0, 36, 12, 28},
    {F::Magma, 15, 31, 4, 28},         {F::Magma, 14, 30, 14, 28},        {F::Gravel, 7, 5, 7, 33},
    {F::Gravel, 11, 12, 11, 33},       {F::Blackstone, 0, 22, 8, 33},     {F::Blackstone, 3, 32, 3, 33},
}};
constexpr std::array<Origin, 79> offset = {{
    {F::OpenSpring, -86, 95, 87, 0},    {F::OpenSpring, -82, 5, 80, 0},
    {F::OpenSpring, -80, 14, 73, 0},    {F::OpenSpring, -86, 72, 75, 0},
    {F::OpenSpring, -83, 13, 74, 0},    {F::OpenSpring, -87, 53, 86, 0},
    {F::OpenSpring, -86, 57, 81, 0},    {F::OpenSpring, -82, 110, 79, 0},
    {F::Fire, -74, 36, 74, 0},          {F::Fire, -76, 11, 85, 0},
    {F::Fire, -73, 80, 82, 0},          {F::Fire, -77, 106, 80, 0},
    {F::Fire, -74, 93, 74, 0},          {F::Fire, -81, 26, 78, 0},
    {F::Fire, -74, 82, 85, 0},          {F::Fire, -80, 28, 73, 0},
    {F::Glowstone, -76, 126, 78, 0},    {F::Glowstone, -83, 13, 80, 0},
    {F::Glowstone, -75, 70, 86, 0},     {F::Glowstone, -88, 101, 83, 0},
    {F::Glowstone, -84, 27, 82, 0},     {F::Glowstone, -81, 44, 81, 0},
    {F::Glowstone, -82, 42, 77, 0},     {F::Glowstone, -81, 122, 78, 0},
    {F::Glowstone, -84, 31, 87, 0},     {F::Glowstone, -77, 44, 73, 0},
    {F::BrownMushroom, -76, 60, 74, 0}, {F::RedMushroom, -88, 61, 72, 0},
    {F::Gold, -88, 38, 65, 10},         {F::Gold, -93, 23, 75, 10},
    {F::Gold, -93, 45, 71, 10},         {F::Gold, -89, 67, 72, 10},
    {F::Gold, -85, 31, 66, 10},         {F::Gold, -86, 104, 67, 10},
    {F::Gold, -93, 114, 74, 10},        {F::Gold, -89, 88, 70, 10},
    {F::Gold, -84, 39, 66, 10},         {F::Gold, -92, 21, 72, 10},
    {F::Quartz, -94, 36, 78, 14},       {F::Quartz, -91, 44, 72, 14},
    {F::Quartz, -90, 33, 74, 14},       {F::Quartz, -95, 32, 78, 14},
    {F::Quartz, -92, 17, 71, 14},       {F::Quartz, -83, 41, 78, 14},
    {F::Quartz, -81, 54, 66, 14},       {F::Quartz, -90, 66, 70, 14},
    {F::Quartz, -84, 29, 64, 14},       {F::Quartz, -91, 34, 69, 14},
    {F::Quartz, -85, 116, 73, 14},      {F::Quartz, -91, 115, 72, 14},
    {F::ClosedSpring, -95, 93, 67, 0},  {F::ClosedSpring, -84, 64, 76, 0},
    {F::ClosedSpring, -88, 88, 64, 0},  {F::ClosedSpring, -82, 100, 67, 0},
    {F::ClosedSpring, -85, 76, 75, 0},  {F::ClosedSpring, -87, 110, 79, 0},
    {F::ClosedSpring, -89, 29, 74, 0},  {F::ClosedSpring, -96, 63, 75, 0},
    {F::ClosedSpring, -81, 67, 67, 0},  {F::ClosedSpring, -87, 112, 74, 0},
    {F::ClosedSpring, -93, 93, 67, 0},  {F::ClosedSpring, -93, 56, 66, 0},
    {F::ClosedSpring, -89, 85, 73, 0},  {F::ClosedSpring, -85, 111, 71, 0},
    {F::ClosedSpring, -87, 22, 64, 0},  {F::ClosedSpring, -94, 96, 77, 0},
    {F::Magma, -81, 30, 79, 28},        {F::Magma, -96, 23, 71, 28},
    {F::Magma, -90, 35, 73, 28},        {F::Magma, -81, 31, 65, 28},
    {F::Magma, -94, 30, 72, 28},        {F::Magma, -91, 33, 69, 28},
    {F::Magma, -91, 28, 75, 28},        {F::Magma, -85, 32, 67, 28},
    {F::Magma, -96, 32, 78, 28},        {F::Gravel, -93, 5, 65, 33},
    {F::Gravel, -95, 29, 64, 33},       {F::Blackstone, -84, 26, 73, 33},
    {F::Blackstone, -82, 33, 66, 33},
}};

// Observed BDS ancient-debris scatter calls, seed 1. The preceding biome
// draw count is supplied to isolate the native scatter/walk stream; mixed
// biome dispatch remains approximate in the production generator.
struct DebrisObservation {
    int cx, cz, draws;
    std::array<std::array<int, 3>, 5> origins;
};
constexpr std::array<DebrisObservation, 70> debrisObservations = {{
    {-6, -2, 2, {{{-91, 11, -32}, {-93, 19, -30}, {-90, 44, -31}, {-90, 64, -18}, {-81, 49, -23}}}},
    {-6, 0, 2, {{{-85, 19, 9}, {-89, 12, 6}, {-91, 12, 13}, {-83, 14, 5}, {-82, 105, 13}}}},
    {-6, 2, 1, {{{-89, 23, 45}, {-95, 15, 41}, {-84, 43, 44}, {-92, 25, 45}, {-94, 41, 33}}}},
    {-6, 4, 1, {{{-85, 23, 70}, {-88, 16, 74}, {-94, 76, 67}, {-95, 33, 78}, {-90, 66, 71}}}},
    {-6, 6, 1, {{{-86, 20, 106}, {-82, 9, 111}, {-85, 55, 104}, {-81, 35, 109}, {-82, 39, 99}}}},
    {-5, -2, 2, {{{-73, 16, -18}, {-77, 8, -19}, {-66, 109, -27}, {-80, 9, -29}, {-65, 104, -29}}}},
    {-5, -1, 2, {{{-74, 14, -3}, {-70, 12, -13}, {-71, 112, -11}, {-69, 96, -4}, {-72, 101, -4}}}},
    {-5, 0, 2, {{{-71, 8, 8}, {-77, 14, 2}, {-80, 18, 9}, {-79, 82, 2}, {-70, 28, 6}}}},
    {-4, -4, 2, {{{-62, 20, -51}, {-59, 15, -58}, {-61, 64, -53}, {-59, 37, -61}, {-62, 41, -63}}}},
    {-4, -2, 2, {{{-56, 15, -32}, {-49, 22, -22}, {-64, 103, -26}, {-62, 8, -27}, {-57, 72, -31}}}},
    {-4, 0, 1, {{{-49, 15, 6}, {-59, 15, 5}, {-64, 74, 10}, {-56, 96, 2}, {-51, 98, 14}}}},
    {-4, 2, 1, {{{-51, 10, 38}, {-49, 20, 34}, {-60, 55, 32}, {-62, 105, 45}, {-64, 51, 43}}}},
    {-4, 4, 1, {{{-49, 13, 75}, {-54, 11, 79}, {-51, 52, 78}, {-59, 61, 73}, {-58, 118, 77}}}},
    {-4, 6, 1, {{{-63, 22, 106}, {-53, 13, 96}, {-55, 27, 100}, {-64, 45, 110}, {-60, 60, 102}}}},
    {-3, -4, 1, {{{-38, 11, -52}, {-48, 16, -64}, {-36, 79, -58}, {-44, 21, -51}, {-48, 110, -54}}}},
    {-3, 0, 1, {{{-48, 15, 7}, {-42, 13, 8}, {-34, 99, 9}, {-36, 13, 0}, {-41, 21, 0}}}},
    {-2, -4, 1, {{{-23, 19, -63}, {-24, 9, -55}, {-31, 119, -62}, {-18, 47, -51}, {-20, 56, -60}}}},
    {-2, -2, 1, {{{-19, 21, -20}, {-20, 20, -29}, {-25, 34, -23}, {-26, 118, -24}, {-18, 23, -22}}}},
    {-2, 0, 1, {{{-21, 13, 13}, {-31, 10, 0}, {-24, 84, 2}, {-20, 81, 10}, {-20, 75, 4}}}},
    {-2, 2, 1, {{{-27, 13, 37}, {-32, 20, 47}, {-20, 113, 44}, {-22, 104, 46}, {-32, 42, 40}}}},
    {-2, 4, 1, {{{-27, 13, 75}, {-25, 15, 70}, {-22, 35, 79}, {-23, 57, 70}, {-23, 66, 71}}}},
    {-2, 6, 1, {{{-28, 8, 110}, {-18, 11, 107}, {-31, 56, 111}, {-23, 32, 97}, {-20, 19, 109}}}},
    {-1, -4, 1, {{{-3, 18, -50}, {-4, 18, -59}, {-3, 65, -56}, {-9, 95, -52}, {-6, 97, -50}}}},
    {-1, 2, 1, {{{-4, 14, 44}, {-15, 19, 42}, {-10, 23, 32}, {-14, 65, 39}, {-15, 9, 38}}}},
    {-1, 3, 1, {{{-6, 22, 54}, {-4, 23, 54}, {-6, 93, 55}, {-4, 88, 55}, {-11, 28, 61}}}},
    {-1, 4, 1, {{{-14, 10, 65}, {-1, 14, 67}, {-4, 83, 65}, {-9, 65, 75}, {-6, 77, 77}}}},
    {-1, 5, 1, {{{-4, 14, 95}, {-7, 10, 80}, {-8, 77, 91}, {-1, 62, 81}, {-8, 36, 95}}}},
    {-1, 6, 1, {{{-4, 16, 110}, {-15, 15, 110}, {-5, 112, 110}, {-10, 44, 97}, {-3, 71, 101}}}},
    {0, -4, 1, {{{4, 9, -59}, {14, 10, -62}, {6, 79, -53}, {0, 45, -56}, {3, 26, -57}}}},
    {0, -2, 1, {{{6, 15, -19}, {14, 21, -29}, {4, 34, -19}, {10, 38, -32}, {8, 11, -26}}}},
    {0, 0, 1, {{{11, 20, 8}, {1, 20, 7}, {12, 14, 9}, {5, 26, 4}, {12, 34, 12}}}},
    {0, 2, 1, {{{2, 10, 44}, {15, 20, 43}, {12, 118, 38}, {3, 9, 32}, {11, 96, 32}}}},
    {0, 4, 1, {{{7, 15, 77}, {3, 16, 70}, {3, 36, 72}, {11, 48, 68}, {3, 12, 76}}}},
    {0, 6, 1, {{{2, 8, 96}, {3, 15, 111}, {10, 17, 101}, {0, 15, 110}, {6, 107, 107}}}},
    {1, -4, 1, {{{23, 14, -60}, {20, 20, -55}, {20, 20, -58}, {19, 29, -53}, {24, 52, -53}}}},
    {1, 2, 1, {{{30, 15, 32}, {23, 22, 34}, {16, 30, 34}, {17, 116, 36}, {29, 103, 36}}}},
    {1, 6, 1, {{{27, 21, 100}, {17, 11, 109}, {22, 42, 110}, {17, 23, 106}, {19, 21, 98}}}},
    {2, -2, 1, {{{45, 21, -17}, {44, 19, -22}, {37, 101, -27}, {40, 56, -18}, {43, 45, -28}}}},
    {2, 2, 1, {{{35, 9, 44}, {32, 19, 45}, {46, 106, 36}, {41, 97, 42}, {35, 93, 39}}}},
    {2, 4, 1, {{{44, 17, 65}, {39, 19, 65}, {34, 37, 67}, {35, 40, 78}, {36, 15, 76}}}},
    {2, 6, 1, {{{45, 11, 98}, {32, 22, 104}, {44, 83, 98}, {46, 20, 108}, {43, 53, 111}}}},
    {3, -4, 1, {{{60, 13, -63}, {51, 12, -59}, {62, 70, -57}, {62, 11, -55}, {51, 111, -54}}}},
    {3, -3, 1, {{{49, 21, -46}, {50, 23, -48}, {57, 8, -37}, {62, 66, -33}, {63, 8, -34}}}},
    {3, -2, 1, {{{56, 22, -23}, {54, 14, -29}, {53, 87, -21}, {61, 13, -26}, {48, 64, -23}}}},
    {3, 2, 1, {{{58, 15, 35}, {60, 18, 40}, {50, 40, 37}, {48, 99, 43}, {54, 58, 36}}}},
    {3, 3, 1, {{{51, 19, 55}, {57, 15, 59}, {51, 91, 49}, {54, 72, 62}, {52, 87, 57}}}},
    {3, 4, 1, {{{58, 20, 68}, {50, 13, 73}, {52, 66, 65}, {58, 29, 68}, {56, 108, 74}}}},
    {3, 5, 1, {{{63, 15, 83}, {48, 21, 90}, {60, 44, 84}, {54, 27, 94}, {50, 17, 83}}}},
    {3, 6, 1, {{{56, 23, 103}, {60, 8, 109}, {55, 117, 98}, {53, 19, 107}, {50, 98, 96}}}},
    {4, -4, 1, {{{66, 8, -57}, {72, 19, -63}, {68, 12, -55}, {77, 28, -57}, {70, 64, -50}}}},
    {4, -2, 1, {{{70, 13, -25}, {76, 18, -32}, {73, 93, -29}, {78, 9, -25}, {69, 29, -20}}}},
    {4, 0, 1, {{{64, 23, 13}, {75, 19, 9}, {64, 70, 3}, {70, 41, 13}, {73, 12, 9}}}},
    {4, 2, 1, {{{75, 17, 32}, {65, 19, 43}, {75, 19, 37}, {76, 53, 33}, {68, 41, 43}}}},
    {4, 3, 1, {{{77, 10, 57}, {77, 22, 51}, {77, 116, 48}, {69, 50, 51}, {65, 90, 55}}}},
    {4, 4, 1, {{{75, 18, 72}, {77, 14, 77}, {66, 45, 78}, {65, 48, 73}, {66, 32, 64}}}},
    {4, 6, 1, {{{68, 19, 102}, {79, 17, 104}, {76, 31, 105}, {77, 76, 99}, {74, 90, 102}}}},
    {5, -2, 1, {{{86, 12, -29}, {90, 17, -26}, {93, 55, -27}, {80, 66, -26}, {93, 83, -32}}}},
    {5, -1, 1, {{{87, 22, -7}, {85, 18, -9}, {80, 18, -13}, {86, 107, -10}, {87, 26, -16}}}},
    {5, 0, 1, {{{95, 23, 12}, {91, 8, 4}, {86, 16, 3}, {83, 109, 9}, {84, 107, 0}}}},
    {5, 1, 1, {{{93, 10, 29}, {94, 19, 23}, {82, 60, 21}, {82, 81, 26}, {94, 9, 31}}}},
    {5, 2, 1, {{{85, 17, 44}, {89, 15, 39}, {90, 87, 37}, {94, 42, 45}, {84, 109, 36}}}},
    {5, 3, 1, {{{90, 15, 53}, {81, 18, 55}, {93, 89, 51}, {85, 32, 53}, {92, 100, 63}}}},
    {5, 4, 1, {{{81, 8, 71}, {81, 9, 77}, {95, 90, 77}, {89, 49, 71}, {86, 21, 72}}}},
    {5, 5, 1, {{{83, 8, 89}, {81, 9, 92}, {93, 8, 88}, {84, 22, 88}, {95, 115, 94}}}},
    {5, 6, 1, {{{84, 20, 104}, {94, 21, 103}, {82, 63, 99}, {94, 64, 98}, {91, 41, 106}}}},
    {6, -2, 1, {{{99, 22, -28}, {101, 8, -22}, {98, 110, -30}, {111, 11, -22}, {98, 92, -21}}}},
    {6, 0, 1, {{{97, 15, 9}, {109, 10, 13}, {100, 14, 0}, {111, 29, 5}, {107, 119, 15}}}},
    {6, 2, 1, {{{107, 23, 38}, {101, 21, 36}, {101, 15, 43}, {110, 80, 39}, {109, 29, 39}}}},
    {6, 4, 1, {{{99, 15, 72}, {96, 9, 65}, {101, 27, 78}, {104, 97, 72}, {102, 22, 68}}}},
    {6, 6, 1, {{{99, 12, 98}, {104, 20, 106}, {97, 22, 104}, {109, 62, 100}, {110, 41, 101}}}},
}};

int main() {
    using namespace perlin::server;
    using perlin::BlockRegistry;
    int checked = 0;
    for (int scenario = 0; scenario < 2; ++scenario) {
        const int cx = scenario ? -6 : 0, cz = scenario ? 4 : 0;
        const auto expected = scenario ? std::span<const Origin>(offset) : std::span<const Origin>(origin);
        std::vector<Origin> actual;
        std::array<int, 11> counts{};
        ScatterSchedule(
            1, cx, cz,
            [&](F kind, int x, int y, int z, int size, perlin::server::bedrock::MersenneTwister& r) {
                actual.push_back({kind, x, y, z, size});
                ++counts[static_cast<size_t>(kind)];
                // The trace observes one successful glowstone start in the first
                // chunk and none in the second. The production writer determines
                // success from terrain; this test isolates the shared RNG schedule.
                if (kind == F::Glowstone && scenario == 0 && x == 21 && y == 43 && z == 20)
                    r.Skip(7500);
                if (kind == F::Fire || kind == F::BrownMushroom || kind == F::RedMushroom)
                    r.Skip(384);
                if (size)
                    r.Skip(3 + size);
            });
        const std::array<int, 11> expectedCounts{8, scenario ? 8 : 1, 10, 1, 1, 10, 16, 16, 9, 2, 2};
        CHECK(counts == expectedCounts);
        auto it = actual.begin();
        for (const auto& observation : expected) {
            it = std::find_if(it, actual.end(), [&](const Origin& candidate) {
                return candidate == observation;
            });
            CHECK(it != actual.end());
            ++it;
            ++checked;
        }
    }
    int debrisChecked = 0;
    for (const auto& obs : debrisObservations) {
        std::vector<DebrisCluster> firstPass, secondPass;
        DebrisSchedule(1, obs.cx, obs.cz, obs.draws, [&](const auto& c) {
            firstPass.push_back(c);
        });
        DebrisSchedule(1, obs.cx, obs.cz, obs.draws, [&](const auto& c) {
            secondPass.push_back(c);
        });
        CHECK(firstPass.size() == 5);
        CHECK(secondPass.size() == 5);
        for (int i = 0; i < 5; ++i) {
            const auto& c = firstPass[i];
            CHECK(c.origin == obs.origins[i]);
            CHECK(c.origin == secondPass[i].origin);
            CHECK(c.count >= 0 && c.count <= (i < 2 ? 3 : 2));
            CHECK(c.count == secondPass[i].count);
            CHECK(c.candidates == secondPass[i].candidates);
            for (int j = 0; j < c.count; ++j) {
                int distance = 0;
                for (int a = 0; a < 3; ++a)
                    distance += std::abs(c.candidates[j][a] - c.origin[a]);
                CHECK(distance <= 2 * j);
                CHECK(distance % 2 == 0);
            }
            ++debrisChecked;
        }
    }
    const auto* env = std::getenv("PERLITE_DATA");
    const std::filesystem::path data = env ? env : "data";
    std::string error;
    CHECK(BlockCatalog::Instance().Load(data.string(), error));
    const auto rock = BlockCatalog::Instance().DefaultBlock("minecraft:netherrack"),
               sentinel = BlockCatalog::Instance().DefaultBlock("minecraft:gold_block");
    const auto quartz = BlockCatalog::Instance().DefaultBlock("minecraft:quartz_ore"),
               gold = BlockCatalog::Instance().DefaultBlock("minecraft:nether_gold_ore");
    const auto debris = BlockCatalog::Instance().DefaultBlock("minecraft:ancient_debris");
    // Six columns of raw chunks are enough for two adjacent five-by-five
    // neighbourhoods. Include an open cavern to exercise glowstone eligibility.
    std::array<ChunkColumn, 30> raw;
    for (auto& chunk : raw)
        for (int y = 1; y < 127; ++y) {
            if (y >= 42 && y <= 59)
                continue;
            for (int x = 0; x < 16; ++x)
                for (int z = 0; z < 16; ++z)
                    chunk.Set(x, y, z, rock);
        }
    auto generate = [&](int cx, ChunkCache<SourceBlocks>& sources) {
        const ChunkColumn* region[kDecorationArea]{};
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                region[DecorationSlot(dx, dz)] = &raw[(dz + 2) * 6 + dx + cx + 2];
        auto out = region[DecorationSlot(0, 0)]->Clone();
        out.Set(8, 25, 8, sentinel);
        DecorateNether(1, cx, 0, region, sources, out);
        return out;
    };
    // Neighbours share their sources and still come out like chunks that are made alone.
    ChunkCache<SourceBlocks> shared(256), alone(256), eastAlone(256);
    const auto first = generate(0, shared), east = generate(1, shared);
    const auto firstAgain = generate(0, alone), eastAgain = generate(1, eastAlone);
    int ores = 0, debrisBlocks = 0;
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 0; y < 128; ++y) {
                const auto block = first.Get(x, y, z);
                CHECK(block == firstAgain.Get(x, y, z));
                CHECK(east.Get(x, y, z) == eastAgain.Get(x, y, z));
                ores += block == quartz || block == gold;
                for (const auto& generated : {&first, &east})
                    if (generated->Get(x, y, z) == debris) {
                        ++debrisBlocks;
                        CHECK(y > 1 && y < 126);
                        CHECK(y < 41 || y > 60);
                        constexpr int sides[6][3] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                                     {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};
                        for (const auto& d : sides)
                            if (x + d[0] >= 0 && x + d[0] < 16 && z + d[2] >= 0 && z + d[2] < 16)
                                CHECK(generated->Get(x + d[0], y + d[1], z + d[2]) != BlockRegistry::kAir);
                    }
                const auto expected =
                    (y == 0 || y == 127 || (y >= 42 && y <= 59)) ? BlockRegistry::kAir : rock;
                CHECK(raw[14].Get(x, y, z) == expected);
            }
    CHECK(ores > 0);
    CHECK(debrisBlocks > 0);
    CHECK(first.Get(8, 25, 8) == sentinel);
    CHECK(east.Get(8, 25, 8) == sentinel);
    std::printf(
        "Nether native feature schedule: %d legacy and %d debris BDS origins match; deterministic replay, exposure checks, raw terrain and structure blocks preserved\n",
        checked, debrisChecked);
    return 0;
}
