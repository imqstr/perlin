#include "world/level/Level.hpp"

#include <cstdio>
#include <random>
#include <vector>

using namespace perlin;

int main() {
    std::mt19937 rng(3);
    int failures = 0;
    const auto check = [&](bool ok, const char* what) {
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failures += !ok;
    };
    for (int distinct : {1, 7, 200, 256, 257, 900}) {
        std::vector<uint16_t> ref(4096);
        for (auto& v : ref)
            v = static_cast<uint16_t>(rng() % distinct * 37);
        Cells16 c;
        c.Load(ref.data());
        bool same = true;
        for (int i = 0; i < 4096; i++)
            same &= c.Get(i) == ref[static_cast<size_t>(i)];
        for (int k = 0; k < 3000; k++) {
            const int cell = static_cast<int>(rng() % 4096);
            const uint16_t v = static_cast<uint16_t>(rng() % 400 * 13);
            c.Set(cell, v);
            ref[static_cast<size_t>(cell)] = v;
        }
        const Cells16 copy = c.Clone();
        std::vector<uint16_t> out(4096);
        copy.CopyOut(0, 4096, out.data());
        same &= out == ref;
        std::vector<uint16_t> run(16);
        copy.CopyOut(1000, 16, run.data());
        same &= std::equal(run.begin(), run.end(), ref.begin() + 1000);
        char what[64];
        std::snprintf(what, sizeof what, "%d distinct ids round-trip (%zu bytes)", distinct, c.Bytes());
        check(same, what);
    }
    std::vector<uint16_t> flat(4096);
    for (int i = 0; i < 4096; ++i)
        flat[i] = (i % 16 < 4) ? 1 + (i % 16) % 3 : 0;
    auto layers = Chunk::PrepareSection(flat.data());
    bool exact = true;
    for (int i = 0; i < 4096; ++i)
        exact &= layers.blocks.Get(i) == flat[i / 256];
    check(exact && layers.blocks.AllZero(1024, 3072), "flat layers preserve order and nonzero air index");
    flat.back() = 65535;
    layers = Chunk::PrepareSection(flat.data());
    check(layers.blocks.Get(4095) == 65535 && !layers.blocks.AllZero(1024, 3072),
          "last column difference disables flat storage");
    Chunk column;
    column.SetSection(0, Chunk::PreparedSection{});
    column.SetSection(1, Chunk::PreparedSection{});
    const auto snapshot = column.Clone();
    const int bottom = Chunk::MIN_Y;
    check(column.HasSection(bottom) && !column.HasSection(bottom + 32), "received air is present");
    column.Set(0, bottom, 0, 7);
    column.SetLiquid(1, bottom, 0, 9);
    std::array<uint8_t, 4096> biomes;
    biomes.fill(8);
    column.SetBiomeSection(1, biomes.data());
    check(column.Get(0, bottom, 0) == 7 && column.GetLiquid(1, bottom, 0) == 9 &&
              column.GetBiome(0, bottom + 16, 0) == 8 && column.Get(0, bottom + 16, 0) == 0 &&
              snapshot.Get(0, bottom, 0) == 0 && snapshot.GetLiquid(1, bottom, 0) == 0 &&
              snapshot.GetBiome(0, bottom + 16, 0) == Chunk::DEFAULT_BIOME,
          "air sections detach independently on block, liquid and biome writes");
    int lo = 11, hi = 22;
    check(!snapshot.YRange(lo, hi) && lo == 11 && hi == 22, "empty column leaves bounds untouched");
    check(column.YRange(lo, hi) && lo == bottom && hi == bottom, "single occupied layer at minimum Y");
    const int top = bottom + Chunk::HEIGHT - 1;
    column.Set(15, top, 15, 42);
    check(column.YRange(lo, hi) && lo == bottom && hi == top, "opposite corners span the full column");
    column.Set(15, top, 15, 0);
    column.Set(0, bottom, 0, 0);
    check(!column.YRange(lo, hi), "cleared sections and secondary liquids do not extend block bounds");
    Chunk::PreparedSection solid;
    solid.uniform = 42;
    column.SetSection(7, std::move(solid));
    check(column.YRange(lo, hi) && lo == bottom + 112 && hi == bottom + 127,
          "uniform section includes both boundary layers");
    Cells16 compactCells;
    std::vector<uint16_t> two(4096, 5);
    two[10] = 9;
    compactCells.Load(two.data());
    check(compactCells.Bytes() < 4200, "a section of two ids takes one byte per cell");
    check(compactCells.AllZero(0, 4096) == false && compactCells.Get(10) == 9, "reads after load");
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
