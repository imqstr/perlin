// The End's generated features: the obsidian pillars of the dragon fight, chorus plants and the small
// floating islands. The central pillar order and coordinates follow the observed Bedrock RNG;
// outer-island and chorus origins use the native chunk decoration stream.
#include "world/level/end/EndGen.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/vanilla/JavaRandom.hpp"
#include "world/level/levelgen/vanilla/NetherGen.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"

#include <cmath>
#include <map>
#include <mutex>
#include <numbers>

namespace perlin::server::theend {
    namespace {
        using vanilla::WorldRandom;

        uint16_t Block(const char* name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        }

        // Java's Util.shuffle over 0..n-1 with a java.util.Random.
        std::vector<int> Shuffled(int n, WorldRandom& random) {
            std::vector<int> list(static_cast<size_t>(n));
            for (int i = 0; i < n; i++)
                list[static_cast<size_t>(i)] = i;
            for (int i = n; i > 1; i--) {
                const int j = random.NextInt(i);
                std::swap(list[static_cast<size_t>(i - 1)], list[static_cast<size_t>(j)]);
            }
            return list;
        }

        int Floor(double v) {
            return static_cast<int>(std::floor(v));
        }

        // Block reads and writes for one chunk being decorated: reads see the chunk itself as it is
        // being written and the undecorated neighbours; writes land only inside the chunk.
        struct View {
            int chunkX, chunkZ;
            const ChunkColumn* const* region;
            ChunkColumn& out;
            std::map<std::array<int, 3>, uint16_t> overlay;
            std::vector<std::array<int, 3>> chorusPositions;
            uint16_t Get(int x, int y, int z) const {
                if (y < 0 || y >= 256)
                    return 0;
                if (auto it = overlay.find({x, y, z}); it != overlay.end())
                    return it->second;
                const int dx = (x >> 4) - chunkX, dz = (z >> 4) - chunkZ;
                if (dx == 0 && dz == 0)
                    return out.Get(x & 15, y, z & 15);
                if (dx < -kDecorationReach || dx > kDecorationReach || dz < -kDecorationReach ||
                    dz > kDecorationReach)
                    return 0;
                const ChunkColumn* c = region[DecorationSlot(dx, dz)];
                return c ? c->Get(x & 15, y, z & 15) : 0;
            }
            void Set(int x, int y, int z, uint16_t block) {
                if (y < 0 || y >= 256)
                    return;
                if ((x >> 4) == chunkX && (z >> 4) == chunkZ)
                    out.Set(x & 15, y, z & 15, block);
                else if (std::abs((x >> 4) - chunkX) <= kDecorationReach &&
                         std::abs((z >> 4) - chunkZ) <= kDecorationReach)
                    overlay[{x, y, z}] = block;
            }
            bool Empty(int x, int y, int z) const {
                return Get(x, y, z) == BlockRegistry::kAir;
            }
            void SetChorus(int x, int y, int z) {
                static const uint16_t plant = Block("minecraft:chorus_plant");
                Set(x, y, z, plant);
                if ((x >> 4) == chunkX && (z >> 4) == chunkZ && y >= 0 && y < 256)
                    chorusPositions.push_back({x, y, z});
            }

            void ConnectChorus() {
                static const uint16_t plant = Block("minecraft:chorus_plant");
                auto& registry = BlockRegistry::Instance();
                const auto connects = [&](int x, int y, int z) {
                    const auto id = Get(x, y, z);
                    if (id == BlockRegistry::kAir)
                        return false;
                    const auto name = registry.Name(id);
                    return name == "minecraft:chorus_plant" || name == "minecraft:chorus_flower";
                };
                for (const auto& [x, y, z] : chorusPositions) {
                    if (Get(x, y, z) != plant)
                        continue;
                    Set(x, y, z,
                        registry.Intern("minecraft:chorus_plant",
                                        {
                                            {"minecraft:connection_down", connects(x, y - 1, z)},
                                            {"minecraft:connection_east", connects(x + 1, y, z)},
                                            {"minecraft:connection_north", connects(x, y, z - 1)},
                                            {"minecraft:connection_south", connects(x, y, z + 1)},
                                            {"minecraft:connection_up", connects(x, y + 1, z)},
                                            {"minecraft:connection_west", connects(x - 1, y, z)},
                                        }));
                }
            }
            // The highest non-air block + 1 (the motion-blocking heightmap of the end's terrain).
            int Top(int x, int z) const {
                for (int y = 255; y >= 0; y--)
                    if (Get(x, y, z) != BlockRegistry::kAir)
                        return y + 1;
                return 0;
            }
        };

        constexpr int kHorizontal[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}}; // north east south west

        bool AllNeighboursEmpty(const View& v, int x, int y, int z, int skip) {
            for (int d = 0; d < 4; d++)
                if (d != skip && !v.Empty(x + kHorizontal[d][0], y, z + kHorizontal[d][1]))
                    return false;
            return true;
        }

        // ChorusFlowerBlock.growTreeRecursive.
        void GrowChorus(View& v, int bx, int by, int bz, bedrock::MersenneTwister& random, int ox, int oz,
                        int reach, int depth) {
            static const uint16_t flower =
                BlockCatalog::Instance().Resolve("minecraft:chorus_flower[age=5]") != BlockRegistry::kAir
                    ? BlockCatalog::Instance().Resolve("minecraft:chorus_flower[age=5]")
                    : Block("minecraft:chorus_flower");
            int height = random.NextInt(4) + 1;
            if (depth == 0)
                height++;
            for (int j = 0; j < height; j++) {
                if (!AllNeighboursEmpty(v, bx, by + j + 1, bz, -1))
                    return;
                v.SetChorus(bx, by + j + 1, bz);
            }
            bool branched = false;
            if (depth < 4) {
                int branches = random.NextInt(4);
                if (depth == 0)
                    branches++;
                for (int k = 0; k < branches; k++) {
                    const int d = random.NextInt(4);
                    const int nx = bx + kHorizontal[d][0], ny = by + height, nz = bz + kHorizontal[d][1];
                    if (std::abs(nx - ox) < reach && std::abs(nz - oz) < reach && v.Empty(nx, ny, nz) &&
                        v.Empty(nx, ny - 1, nz) && AllNeighboursEmpty(v, nx, ny, nz, (d + 2) % 4)) {
                        branched = true;
                        v.SetChorus(nx, ny, nz);
                        GrowChorus(v, nx, ny, nz, random, ox, oz, reach, depth + 1);
                    }
                }
            }
            if (!branched)
                v.Set(bx, by + height, bz, flower);
        }

        void SpikeInto(const Spike& s, int chunkX, int chunkZ, ChunkColumn& out) {
            const int r = s.radius + 2;
            if (s.x + r < chunkX * 16 || s.x - r > chunkX * 16 + 15 || s.z + r < chunkZ * 16 ||
                s.z - r > chunkZ * 16 + 15)
                return;
            PlaceSpike(s, [&](int x, int y, int z, uint16_t block) {
                if ((x >> 4) == chunkX && (z >> 4) == chunkZ)
                    out.Set(x & 15, y, z & 15, block);
            });
        }

        bool CageHasBar(int dx, int dz, int layer) {
            return std::abs(dx) <= 2 && std::abs(dz) <= 2 &&
                   (std::abs(dx) == 2 || std::abs(dz) == 2 || layer == 3);
        }
    }

    void PlaceSpike(const Spike& s, const std::function<void(int, int, int, uint16_t)>& set) {
        static const uint16_t obsidian = Block("minecraft:obsidian");
        static const uint16_t bedrock =
            BlockCatalog::Instance().Resolve("minecraft:bedrock[infiniburn_bit=true]");
        const int r = s.radius;
        for (int x = s.x - r; x <= s.x + r; x++)
            for (int z = s.z - r; z <= s.z + r; z++) {
                const int dx = x - s.x, dz = z - s.z;
                const bool inside = dx * dx + dz * dz <= r * r + 1;
                for (int y = 0; y <= s.height + 10; y++) {
                    if (inside && y < s.height)
                        set(x, y, z, obsidian);
                    else if (y > 65)
                        set(x, y, z, BlockRegistry::kAir);
                }
            }
        if (s.guarded)
            for (int k = -2; k <= 2; k++)
                for (int l = -2; l <= 2; l++)
                    for (int h = 0; h <= 3; h++)
                        if (CageHasBar(k, l, h)) {
                            const uint16_t bars = BlockRegistry::Instance().Intern(
                                "minecraft:iron_bars",
                                {
                                    {"minecraft:connection_east", CageHasBar(k + 1, l, h)},
                                    {"minecraft:connection_north", CageHasBar(k, l - 1, h)},
                                    {"minecraft:connection_south", CageHasBar(k, l + 1, h)},
                                    {"minecraft:connection_west", CageHasBar(k - 1, l, h)},
                                });
                            set(s.x + k, s.height + h, s.z + l, bars);
                        }
        set(s.x, s.height, s.z, bedrock);
    }

    const std::vector<Spike>& Spikes(int64_t seed) {
        static std::mutex mutex;
        static std::map<int64_t, std::vector<Spike>> cache;
        std::lock_guard lock(mutex);
        auto& spikes = cache[seed];
        if (!spikes.empty())
            return spikes;
        // BDS shuffles forward using the world's low 32-bit MT19937 seed.
        // The first slot lies at +X, and integer coordinates truncate toward zero.
        bedrock::MersenneTwister order(static_cast<uint32_t>(seed));
        std::array<int, 10> sizes{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
        for (int i = 1; i < 10; ++i)
            std::swap(sizes[i], sizes[order.NextInt(i + 1)]);
        for (int j = 0; j < 10; j++) {
            const double angle = std::numbers::pi / 5.0 * j;
            Spike s;
            s.x = static_cast<int>(42.0 * std::cos(angle));
            s.z = static_cast<int>(42.0 * std::sin(angle));
            const int size = sizes[static_cast<size_t>(j)];
            s.radius = 2 + size / 3;
            s.height = 76 + size * 3;
            s.guarded = size == 1 || size == 2;
            spikes.push_back(s);
        }
        return spikes;
    }

    const std::vector<GatewaySlot>& Gateways(int64_t seed) {
        static std::mutex mutex;
        static std::map<int64_t, std::vector<GatewaySlot>> cache;
        std::lock_guard lock(mutex);
        auto& slots = cache[seed];
        if (!slots.empty())
            return slots;
        WorldRandom random = WorldRandom::Legacy(seed);
        const std::vector<int> order = Shuffled(20, random);
        for (int i : order) {
            const double angle = 2.0 * (-std::numbers::pi + 0.15707963267948966 * i);
            slots.push_back({Floor(96.0 * std::cos(angle)), 75, Floor(96.0 * std::sin(angle))});
        }
        return slots;
    }

    void PlaceSpikes(int64_t seed, int chunkX, int chunkZ, ChunkColumn& out) {
        for (const Spike& s : Spikes(seed))
            SpikeInto(s, chunkX, chunkZ, out);
    }

    void Decorate(int64_t seed, int chunkX, int chunkZ, const ChunkColumn* const region[], ChunkColumn& out,
                  const vanilla::LegacyEndDensity& density) {
        View view{chunkX, chunkZ, region, out, {}, {}};
        static const uint16_t endStone = Block("minecraft:end_stone");
        const uint32_t levelSeed = static_cast<uint32_t>(seed);
        const auto multipliers = bedrock::LargeFeatureMultipliers(levelSeed);
        // Origins span [8,23] in each source chunk. Include every adjacent
        // source that can reach the target, retaining temporary neighbour writes.
        for (int oz = -2; oz <= 1; ++oz)
            for (int ox = -2; ox <= 1; ++ox) {
                const int cx = chunkX + ox, cz = chunkZ + oz;
                if (int64_t(cx) * cx + int64_t(cz) * cz <= 4096)
                    continue;
                const float h = density.IslandHeight(cx * 2 + 1, cz * 2 + 1);
                bedrock::MersenneTwister r(bedrock::DecorationSeed(levelSeed, multipliers, cx, cz));
                // The vanilla pre-decoration pass advances the source stream before the island/chorus pass.
                r.NextU32();
                const int minX = cx * 16, minZ = cz * 16;
                if (h < -20.0f && r.NextInt(14) == 0) {
                    const int x = minX + 8 + r.NextInt(16), y = 55 + r.NextInt(16),
                              z = minZ + 8 + r.NextInt(16);
                    const auto island = [&] {
                        float size = 4.0f + r.NextInt(3);
                        for (int dy = 0; size > 0.5f; --dy) {
                            for (int dx = Floor(-size); dx <= static_cast<int>(std::ceil(size)); ++dx)
                                for (int dz = Floor(-size); dz <= static_cast<int>(std::ceil(size)); ++dz)
                                    if (float(dx * dx + dz * dz) <= (size + 1) * (size + 1))
                                        view.Set(x + dx, y + dy, z + dz, endStone);
                            size -= 0.5f + r.NextInt(2);
                        }
                    };
                    island();
                    if (r.NextInt(4) == 0)
                        island();
                }
                if (h > 40.0f) {
                    const int count = r.NextInt(5);
                    for (int i = 0; i < count; ++i) {
                        const int x = minX + 8 + r.NextInt(16), z = minZ + 8 + r.NextInt(16);
                        const int y = view.Top(x, z);
                        if (y <= 0 || !view.Empty(x, y, z) || view.Get(x, y - 1, z) != endStone)
                            continue;
                        view.SetChorus(x, y, z);
                        GrowChorus(view, x, y, z, r, x, z, 8, 0);
                    }
                }
            }
        view.ConnectChorus();
        // The pillars are fixed shapes: whatever part of them falls in this chunk.
        if (std::abs(chunkX) <= 4 && std::abs(chunkZ) <= 4)
            PlaceSpikes(seed, chunkX, chunkZ, out);
    }
}
