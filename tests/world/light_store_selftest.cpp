// The kept chunk light (LightStore) against the window lighting (ChunkLighting::Compute) it replaces: the same
// value in every cell of every chunk after chunks arrive in any order, blocks change (sources, opaque, filtering
// and half blocks), chunks go away and come back. Usage: light_store_selftest [seed] [rounds]
#include "world/level/Level.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/lighting/ChunkLighting.hpp"
#include "world/level/lighting/LightRegistry.hpp"
#include "world/level/lighting/LightStore.hpp"

#include <gtest/gtest.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

using namespace perlin;

namespace {
    uint16_t kStone, kDirt, kGrass, kLeaves, kWater, kGlow, kTorch, kSlab, kGlass;

    uint32_t Hash(int x, int y, int z) {
        uint32_t h = static_cast<uint32_t>(x) * 374761393u + static_cast<uint32_t>(y) * 668265263u +
                     static_cast<uint32_t>(z) * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }
    float Value(float x, float z) {
        const int ix = static_cast<int>(std::floor(x)), iz = static_cast<int>(std::floor(z));
        const float fx = x - static_cast<float>(ix), fz = z - static_cast<float>(iz);
        const auto v = [&](int a, int b) {
            return static_cast<float>(Hash(a, 0, b) & 0xFFFF) / 65535.0f;
        };
        const float sx = fx * fx * (3 - 2 * fx), sz = fz * fz * (3 - 2 * fz);
        const float a = v(ix, iz) + (v(ix + 1, iz) - v(ix, iz)) * sx;
        const float b = v(ix, iz + 1) + (v(ix + 1, iz + 1) - v(ix, iz + 1)) * sx;
        return a + (b - a) * sz;
    }
    int Height(int x, int z) {
        return 40 + static_cast<int>(Value(x / 23.0f, z / 23.0f) * 40.0f + Value(x / 7.0f, z / 7.0f) * 8.0f);
    }
    uint16_t BlockAt(int x, int y, int z) {
        const int h = Height(x, z);
        if (y <= -60)
            return kStone;
        if (y < h) {
            const float c = Value(x / 9.0f + y * 0.41f, z / 9.0f - y * 0.23f);
            if (y < h - 4 && c > 0.68f) {
                const uint32_t r = Hash(x, y, z);
                if ((r & 255) == 0)
                    return kGlow;
                if ((r & 255) == 1)
                    return kTorch;
                return 0;
            }
            if ((Hash(x, y, z) & 127) == 3)
                return kSlab;
            return y < h - 3 ? kStone : kDirt;
        }
        if (y == h)
            return kGrass;
        if (y < 50)
            return kWater;
        if ((Hash(x, 9, z) % 61) == 0 && y <= h + 5)
            return kLeaves;
        if ((Hash(x, y, z) % 997) == 0 && y < h + 12)
            return kGlass;
        return 0;
    }

    uint16_t Intern(const char* name, int32_t net) {
        BlockRegistry& pal = BlockRegistry::Instance();
        const uint16_t id = pal.Intern(net);
        pal.LearnName(net, name);
        return id;
    }

    void FillChunk(Level& level, int cx, int cz) {
        level.EnsureChunk(cx, cz);
        std::vector<uint16_t> cells(4096);
        for (int sy = -4; sy < 20; sy++) {
            bool any = false;
            for (int x = 0; x < 16; x++)
                for (int z = 0; z < 16; z++)
                    for (int y = 0; y < 16; y++) {
                        const uint16_t id = BlockAt(cx * 16 + x, sy * 16 + y, cz * 16 + z);
                        cells[static_cast<size_t>(x * 256 + z * 16 + y)] = id;
                        any |= id != 0;
                    }
            if (any)
                level.SetSubChunk(cx, cz, sy, cells.data());
        }
        level.MarkComplete(cx, cz);
    }

    void Compare(Level& level, const ChunkPos& pos, const char* when) {
        ChunkLighting::Result want, got;
        constexpr int yLo = Chunk::MIN_Y, yHi = Chunk::MIN_Y + Chunk::HEIGHT - 1;
        if (!ChunkLighting::Compute(level, pos, yLo, yHi, want))
            return;
        LightStore::ExtractMesh(level, LightRegistry::Instance(), pos, yLo, yHi, got);
        for (int y = yLo; y <= yHi; y++)
            for (int z = -1; z <= 16; z++)
                for (int x = -1; x <= 16; x++) {
                    const uint8_t a = want.At(x, y, z), b = got.At(x, y, z);
                    ASSERT_EQ(a, b) << "  " << when << ": chunk (" << pos.x << "," << pos.z << ") cell (" << x
                                    << "," << y << "," << z << "): window sky " << (a >> 4) << " block "
                                    << (a & 15) << ", store sky " << (b >> 4) << " block " << (b & 15);
                }
    }
}

class LightStoreTest : public testing::Test {
protected:
    LightStoreTest() {
        kStone = Intern("minecraft:stone", -910001);
        kDirt = Intern("minecraft:dirt", -910002);
        kGrass = Intern("minecraft:grass_block", -910003);
        kLeaves = Intern("minecraft:oak_leaves", -910004);
        kWater = Intern("minecraft:water", -910005);
        kGlow = Intern("minecraft:glowstone", -910006);
        kTorch = Intern("minecraft:torch", -910007);
        kSlab = Intern("minecraft:stone_slab", -910008);
        kGlass = Intern("minecraft:glass", -910009);
        registry.SetCustom("minecraft:glowstone", 15, 15);
        registry.SetCustom("minecraft:torch", 14, 0);
        registry.SetCustom("minecraft:oak_leaves", 0, 1);
        registry.SetCustom("minecraft:water", 0, 2);
        registry.SetCustom("minecraft:glass", 0, 0);
        registry.SetCustom("minecraft:stone_slab", 0, 0);
        // As in the game, where an edit then relights only what it changed.
        registry.LoadRules("{}");
        registry.SetDerivedOpacity([](uint16_t id) {
            return id == 0 ? 0 : 15;
        });
        // The slab covers its whole bottom face and the lower half of each side.
        registry.SetOcclusion([](uint16_t id, FaceOcclusion& out) {
            if (id != kSlab)
                return false;
            for (int w = 0; w < 4; w++)
                out.bits[0][w] = ~0ull;
            for (int dir = 2; dir < 6; dir++)
                out.bits[dir][0] = out.bits[dir][1] = ~0ull;
            return true;
        });
    }

    LightRegistry& registry = LightRegistry::Instance();
};

TEST_F(LightStoreTest, PluginRulesRelight) {
    // A real plugin override must alter propagation, not only a rendered gamma value.
    Level level;
    level.EnsureChunk(0, 0);
    level.SetBlock(8, 64, 8, kStone);
    level.MarkComplete(0, 0);
    auto sample = [&] {
        ChunkLighting::Result lit;
        std::lock_guard lock(level.mutex);
        LightStore::For(level, registry).Extract(level, {0, 0}, 64, 64, lit);
        return ChunkLighting::Result::Block(lit.At(9, 64, 8));
    };
    EXPECT_EQ(sample(), 0);
    const auto epoch = registry.PluginEpoch();
    EXPECT_TRUE(registry.ReplacePluginRules("lighting_test", {{"stone", 15, 0}}));
    EXPECT_NE(registry.PluginEpoch(), epoch);
    EXPECT_EQ(registry.Resolve(kStone).emission, 15);
    EXPECT_EQ(sample(), 14);
    registry.DropPluginLighting("lighting_test");
    EXPECT_EQ(registry.Resolve(kStone).emission, 0);
    EXPECT_EQ(sample(), 0);
}

TEST_F(LightStoreTest, BorderEditsRedrawNeighboursOnce) {
    // Neighbours are drawn again when an edit away from the border changes the light on it, and only then.
    Level level;
    for (int cx = -1; cx <= 1; cx++)
        for (int cz = -1; cz <= 1; cz++) {
            level.EnsureChunk(cx, cz);
            level.MarkComplete(cx, cz);
        }
    const auto drain = [&] {
        std::vector<DirtyChunk> dirty;
        level.DrainDirty(dirty);
        return dirty;
    };
    const auto mesh = [&](const ChunkPos& pos) {
        ChunkLighting::Result lit;
        LightStore::ExtractMesh(level, registry, pos, 48, 80, lit);
        return lit;
    };
    uint64_t border = 0;
    const auto redrawsNeighbours = [&](int x, int y, int z, uint16_t block) {
        level.SetBlock(x, y, z, block);
        for (const DirtyChunk& d : drain())
            border = d.borderVersion;
        mesh({0, 0});
        const auto after = drain();
        return after.size() == 1 && after.front().pos == ChunkPos{0, 0} &&
               after.front().borderVersion > border;
    };
    mesh({0, 0});
    drain();
    EXPECT_TRUE(redrawsNeighbours(3, 64, 8, kTorch))
        << "a torch placed near the border reaches the neighbours";
    EXPECT_EQ(ChunkLighting::Result::Block(mesh({-1, 0}).At(15, 64, 8)), 10)
        << "the neighbour holds the torch's light";
    EXPECT_TRUE(redrawsNeighbours(3, 64, 8, 0)) << "removing it takes the light back from the neighbours";
    EXPECT_EQ(ChunkLighting::Result::Block(mesh({-1, 0}).At(15, 64, 8)), 0) << "the neighbour is dark again";
    EXPECT_FALSE(redrawsNeighbours(8, 64, 8, kGlass)) << "an edit that lights nothing redraws one chunk";
    EXPECT_FALSE(redrawsNeighbours(0, 64, 8, kTorch))
        << "an edit on the border redraws the neighbours only once";
}

TEST_F(LightStoreTest, MatchesAFreshSolveUnderEdits) {
    std::mt19937 rng(1);
    const int radius = 3;
    for (int round = 0; round < 3; round++) {
        Level level;
        std::vector<ChunkPos> order;
        for (int cx = -radius; cx <= radius; cx++)
            for (int cz = -radius; cz <= radius; cz++)
                order.push_back({cx + round * 50, cz});
        std::shuffle(order.begin(), order.end(), rng);

        // Chunks arrive in a random order, meshes asked for along the way.
        std::vector<ChunkPos> present;
        for (const ChunkPos& p : order) {
            FillChunk(level, p.x, p.z);
            present.push_back(p);
            for (int k = 0; k < 2; k++)
                Compare(level, present[rng() % present.size()], "arrival");
        }
        for (const ChunkPos& p : present)
            Compare(level, p, "all arrived");

        // Block edits: sources, opaque, filtering, half blocks; at borders as often as inside.
        const uint16_t palette[] = {0, kStone, kGlow, kTorch, kLeaves, kWater, kSlab, kGlass};
        for (int e = 0; e < 120; e++) {
            const ChunkPos p = present[rng() % present.size()];
            const int lx = (rng() % 3 == 0) ? (rng() % 2 ? 0 : 15) : static_cast<int>(rng() % 16);
            const int lz = static_cast<int>(rng() % 16);
            const int x = p.x * 16 + lx, z = p.z * 16 + lz;
            const int y = Height(x, z) + static_cast<int>(rng() % 12) - 6;
            level.SetBlock(x, y, z, palette[rng() % std::size(palette)]);
            if (e % 3 == 0)
                Compare(level,
                        {(x + static_cast<int>(rng() % 33) - 16) >> 4,
                         (z + static_cast<int>(rng() % 33) - 16) >> 4},
                        "edit");
        }
        for (const ChunkPos& p : present)
            Compare(level, p, "after edits");

        // Chunks go away and come back.
        for (int k = 0; k < 10; k++) {
            const size_t i = rng() % present.size();
            const ChunkPos p = present[i];
            level.RemoveChunk(p.x, p.z);
            present.erase(present.begin() + static_cast<long>(i));
            for (int dz = -1; dz <= 1; dz++)
                for (int dx = -1; dx <= 1; dx++)
                    if (level.HasChunk(p.x + dx, p.z + dz))
                        Compare(level, {p.x + dx, p.z + dz}, "removal");
            if (k % 2 == 0) {
                FillChunk(level, p.x, p.z);
                present.push_back(p);
                Compare(level, p, "return");
            }
        }
        for (const ChunkPos& p : present)
            Compare(level, p, "final");
    }
}

TEST_F(LightStoreTest, EqualChunksKeepTheirOwnLight) {
    Level level;
    std::vector<uint16_t> ground(4096);
    for (size_t cell = 0; cell < ground.size(); cell++)
        ground[cell] = (cell & 15) < 4 ? kDirt : 0;
    std::vector<ChunkPos> present;
    for (int cx = -1; cx <= 1; cx++)
        for (int cz = -1; cz <= 1; cz++) {
            level.EnsureChunk(cx, cz);
            level.SetSubChunk(cx, cz, 0, ground.data());
            level.MarkComplete(cx, cz);
            present.push_back({cx, cz});
        }
    const auto compare = [&](const char* when) {
        for (const ChunkPos& pos : present)
            Compare(level, pos, when);
    };
    compare("equal chunks");
    level.SetBlock(1, 4, 8, kTorch);
    compare("a torch near the border");
    level.SetBlock(-3, 3, 8, 0);
    level.SetBlock(-3, 2, 8, 0);
    compare("a hole next door");
    level.SetBlock(1, 4, 8, 0);
    compare("without the torch");
}

TEST_F(LightStoreTest, EditsReachFarBelowAndNextDoor) {
    Level level;
    const std::vector<uint16_t> stone(4096, kStone);
    std::vector<ChunkPos> present;
    for (int cx = -1; cx <= 1; cx++)
        for (int cz = -1; cz <= 1; cz++) {
            level.EnsureChunk(cx, cz);
            level.SetSubChunk(cx, cz, 0, stone.data());
            level.MarkComplete(cx, cz);
            present.push_back({cx, cz});
        }
    const auto compare = [&](const char* when) {
        for (const ChunkPos& pos : present)
            Compare(level, pos, when);
    };
    compare("a stone floor");
    for (const uint16_t roof : {kStone, kSlab, kWater, kLeaves, uint16_t(0)}) {
        level.SetBlock(8, 200, 8, roof);
        level.SetBlock(8, Chunk::MIN_Y + Chunk::HEIGHT - 1, 8, roof);
        compare("a roof high above");
        for (int y = 15; y >= 0; y--)
            level.SetBlock(15, y, 8, y % 5 ? 0 : roof);
        compare("a shaft on the border");
        for (int y = 15; y >= 0; y--)
            level.SetBlock(15, y, 8, kStone);
        level.SetBlock(16, 8, 8, kTorch);
        level.SetBlock(15, 8, 8, 0);
        compare("both sides of the border at once");
        level.SetBlock(16, 8, 8, kStone);
        compare("the torch walled up");
    }
}

TEST_F(LightStoreTest, ForgetsUnloadedChunks) {
    // A player moving along leaves chunks behind with no meshed neighbour; the store must let them go.
    Level trail;
    for (int x = 0; x < 80; x++)
        for (int z = 0; z < 2; z++) {
            FillChunk(trail, x, z);
            std::lock_guard lock(trail.mutex);
            ChunkLighting::Result r;
            LightStore::For(trail, LightRegistry::Instance()).Extract(trail, {x, z}, -20, 120, r);
        }
    for (int x = 0; x < 76; x++)
        for (int z = 0; z < 2; z++)
            trail.RemoveChunk(x, z);
    {
        ChunkLighting::Result r;
        LightStore::ExtractMesh(trail, LightRegistry::Instance(), {79, 0}, -20, 120, r);
    }
    const size_t kept = LightStore::For(trail, LightRegistry::Instance()).Chunks();

    EXPECT_LE(kept, trail.chunks.size()) << "the store keeps unloaded chunks";
    Compare(trail, {77, 0}, "after the trail sweep");
}
