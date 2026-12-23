#include "world/level/end/EndGen.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"
#include "world/level/levelgen/end/EndDensity.hpp"

#include <cmath>
#include <numbers>
#include <unordered_map>
#include <vector>

namespace perlin::server::theend {
    namespace {
        uint16_t Block(const char* name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        }

        int Floor(double v) {
            return static_cast<int>(std::floor(v));
        }

        struct ChorusBlocks {
            uint16_t plant = Block("minecraft:chorus_plant");
            uint16_t flower = [] {
                const uint16_t dead = BlockCatalog::Instance().Resolve("minecraft:chorus_flower[age=5]");
                return dead != BlockRegistry::kAir ? dead : Block("minecraft:chorus_flower");
            }();
            std::array<uint16_t, 64> connected{}; // by a bit for each of kSides
            static constexpr int kSides[6][3] = {{0, -1, 0}, {1, 0, 0}, {0, 0, -1},
                                                 {0, 0, 1},  {0, 1, 0}, {-1, 0, 0}};
            ChorusBlocks() {
                static constexpr const char* names[6] = {"down", "east", "north", "south", "up", "west"};
                for (size_t mask = 0; mask < connected.size(); ++mask) {
                    StateList states;
                    for (size_t side = 0; side < 6; ++side) {
                        states.emplace_back(std::string("minecraft:connection_") + names[side],
                                            ((mask >> side) & 1) != 0);
                    }
                    connected[mask] =
                        BlockRegistry::Instance().Intern("minecraft:chorus_plant", std::move(states));
                }
            }
            static const ChorusBlocks& Get() {
                static const ChorusBlocks blocks;
                return blocks;
            }
        };

        // Reads see the chunk as it is written and what was placed around it; writes stay in the chunk.
        struct View {
            int chunkX, chunkZ;
            const ChunkColumn* const* region;
            ChunkColumn& out;
            const ChorusBlocks& chorus = ChorusBlocks::Get();
            std::unordered_map<uint32_t, uint16_t> around;
            std::vector<std::array<int, 3>> chorusPositions;

            bool Inside(int x, int z) const {
                return (x >> 4) == chunkX && (z >> 4) == chunkZ;
            }
            uint32_t Key(int x, int y, int z) const {
                constexpr int reach = kDecorationReach * 16, side = kDecorationSide * 16;
                return static_cast<uint32_t>(
                    ((x - chunkX * 16 + reach) * side + (z - chunkZ * 16 + reach)) * 256 + y);
            }
            uint16_t Get(int x, int y, int z) const {
                if (y < 0 || y >= 256)
                    return 0;
                if (Inside(x, z))
                    return out.Get(x & 15, y, z & 15);
                const int dx = (x >> 4) - chunkX, dz = (z >> 4) - chunkZ;
                if (std::abs(dx) > kDecorationReach || std::abs(dz) > kDecorationReach)
                    return 0;
                if (const auto it = around.find(Key(x, y, z)); it != around.end())
                    return it->second;
                const ChunkColumn* c = region[DecorationSlot(dx, dz)];
                return c ? c->Get(x & 15, y, z & 15) : 0;
            }
            void Set(int x, int y, int z, uint16_t block) {
                if (y < 0 || y >= 256)
                    return;
                if (Inside(x, z))
                    out.Set(x & 15, y, z & 15, block);
                else if (std::abs((x >> 4) - chunkX) <= kDecorationReach &&
                         std::abs((z >> 4) - chunkZ) <= kDecorationReach)
                    around[Key(x, y, z)] = block;
            }
            bool Empty(int x, int y, int z) const {
                return Get(x, y, z) == BlockRegistry::kAir;
            }
            void SetChorus(int x, int y, int z) {
                Set(x, y, z, chorus.plant);
                if (Inside(x, z) && y >= 0 && y < 256)
                    chorusPositions.push_back({x, y, z});
            }
            // Gives every stem of the chunk the arms that reach its neighbours.
            void ConnectChorus() {
                std::vector<uint16_t> shapes;
                shapes.reserve(chorusPositions.size());
                for (const auto& [x, y, z] : chorusPositions) {
                    size_t mask = 0;
                    for (size_t side = 0; side < 6; ++side) {
                        const auto& d = ChorusBlocks::kSides[side];
                        const uint16_t id = Get(x + d[0], y + d[1], z + d[2]);
                        mask |= static_cast<size_t>(id == chorus.plant || id == chorus.flower) << side;
                    }
                    const uint16_t here = Get(x, y, z);
                    shapes.push_back(here == chorus.plant ? chorus.connected[mask] : here);
                }
                for (size_t i = 0; i < shapes.size(); ++i) {
                    const auto& [x, y, z] = chorusPositions[i];
                    Set(x, y, z, shapes[i]);
                }
            }
            // One above the highest block.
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
                v.Set(bx, by + height, bz, v.chorus.flower);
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

    std::array<Spike, 10> Spikes(int64_t seed) {
        // The shuffle uses the world's low 32 bits; coordinates truncate toward zero.
        bedrock::MersenneTwister order(static_cast<uint32_t>(seed));
        std::array<int, 10> sizes{0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
        for (int i = 1; i < 10; ++i)
            std::swap(sizes[i], sizes[order.NextInt(i + 1)]);
        std::array<Spike, 10> spikes;
        for (int j = 0; j < 10; j++) {
            const double angle = std::numbers::pi / 5.0 * j;
            Spike& s = spikes[static_cast<size_t>(j)];
            s.x = static_cast<int>(42.0 * std::cos(angle));
            s.z = static_cast<int>(42.0 * std::sin(angle));
            const int size = sizes[static_cast<size_t>(j)];
            s.radius = 2 + size / 3;
            s.height = 76 + size * 3;
            s.guarded = size == 1 || size == 2;
        }
        return spikes;
    }

    std::array<GatewaySlot, 20> Gateways(int64_t seed) {
        bedrock::LegacyRandom random(seed);
        std::array<int, 20> order;
        for (int i = 0; i < 20; i++)
            order[static_cast<size_t>(i)] = i;
        for (int i = 20; i > 1; i--)
            std::swap(order[static_cast<size_t>(i - 1)], order[static_cast<size_t>(random.NextInt(i))]);
        std::array<GatewaySlot, 20> slots;
        for (size_t i = 0; i < slots.size(); i++) {
            const double angle = 2.0 * (-std::numbers::pi + 0.15707963267948966 * order[i]);
            slots[i] = {Floor(96.0 * std::cos(angle)), 75, Floor(96.0 * std::sin(angle))};
        }
        return slots;
    }

    void PlaceSpikes(int64_t seed, int chunkX, int chunkZ, ChunkColumn& out) {
        for (const Spike& s : Spikes(seed))
            SpikeInto(s, chunkX, chunkZ, out);
    }

    void Decorate(int64_t seed, int chunkX, int chunkZ, const ChunkColumn* const region[], ChunkColumn& out,
                  const Density& density) {
        View view{chunkX, chunkZ, region, out};
        static const uint16_t endStone = Block("minecraft:end_stone");
        const uint32_t levelSeed = static_cast<uint32_t>(seed);
        const auto multipliers = bedrock::LargeFeatureMultipliers(levelSeed);
        const IslandField field = density.Islands(chunkX - 2, chunkZ - 2, chunkX + 1, chunkZ + 1);
        // Origins lie 8 to 23 blocks into each source chunk.
        for (int oz = -2; oz <= 1; ++oz)
            for (int ox = -2; ox <= 1; ++ox) {
                const int cx = chunkX + ox, cz = chunkZ + oz;
                if (int64_t(cx) * cx + int64_t(cz) * cz <= 4096)
                    continue;
                const float h = field.Height(cx * 2 + 1, cz * 2 + 1);
                bedrock::MersenneTwister r(bedrock::DecorationSeed(levelSeed, multipliers, cx, cz));
                r.Skip(1);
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
