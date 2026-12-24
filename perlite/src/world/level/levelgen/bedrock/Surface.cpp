#include "world/level/levelgen/bedrock/Surface.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/bedrock/BiomeTags.hpp"

#include <cmath>
#include <string>

namespace perlin::server::bedrock {

    // ---------------------------------------------------------------- simplex

    namespace {
        constexpr float kGradients[16][3] = {
            {1, 1, 0}, {-1, 1, 0}, {1, -1, 0}, {-1, -1, 0}, {1, 0, 1}, {-1, 0, 1}, {1, 0, -1}, {-1, 0, -1},
            {0, 1, 1}, {0, -1, 1}, {0, 1, -1}, {0, -1, -1}, {1, 1, 0}, {0, -1, 1}, {-1, 1, 0}, {0, -1, -1},
        };
        int FastFloor(float v) {
            return SatCast(v) - (v <= 0.0f ? 1 : 0);
        }
        float Corner2(int g, float x, float y) {
            const float f = 0.5f - x * x - y * y;
            if (f < 0.0f)
                return 0.0f;
            return f * f * f * f * (kGradients[g][0] * x + kGradients[g][1] * y);
        }
        float Corner3(int g, float x, float y, float z) {
            const float f = ((0.6f - x * x) - y * y) - z * z;
            if (f < 0.0f)
                return 0.0f;
            return ((kGradients[g][2] * z + kGradients[g][0] * x) + kGradients[g][1] * y) * f * f * f * f;
        }
        constexpr float kSkew2 = 0.36602542f, kUnskew2 = 0.21132487f, kSkew3 = 0.33333334f,
                        kUnskew3 = 0.16666667f;
    }

    template <class R> SurfaceSimplex::SurfaceSimplex(R& random, bool newOrder) {
        const float a = random.NextFloat(), b = random.NextFloat(), c = random.NextFloat();
        origin = newOrder ? std::array<float, 3>{a * 256.0f, b * 256.0f, c * 256.0f}
                          : std::array<float, 3>{c * 256.0f, b * 256.0f, a * 256.0f};
        perm.fill(0);
        for (int i = 0; i < 256; i++)
            perm[static_cast<size_t>(i)] = static_cast<uint8_t>(i);
        for (int i = 0; i < 256; i++) {
            const int j = random.NextInt(256 - i) + i;
            std::swap(perm[static_cast<size_t>(i)], perm[static_cast<size_t>(j)]);
            perm[static_cast<size_t>(i + 256)] = perm[static_cast<size_t>(i)];
        }
    }
    template SurfaceSimplex::SurfaceSimplex(MersenneTwister&, bool);
    template SurfaceSimplex::SurfaceSimplex(Xoroshiro&, bool);

    float SurfaceSimplex::Corners2d(float x, float y) const {
        const float skew = (x + y) * kSkew2;
        const int i = FastFloor(x + skew), j = FastFloor(y + skew);
        const float unskew = static_cast<float>(i + j) * kUnskew2;
        const float x0 = x - (static_cast<float>(i) - unskew), y0 = y - (static_cast<float>(j) - unskew);
        const int i1 = x0 > y0 ? 1 : 0, j1 = x0 > y0 ? 0 : 1;
        const float x1 = x0 - static_cast<float>(i1) + kUnskew2, y1 = y0 - static_cast<float>(j1) + kUnskew2;
        const float x2 = x0 - 1.0f + (kUnskew2 + kUnskew2), y2 = y0 - 1.0f + (kUnskew2 + kUnskew2);
        const int ii = i & 255, jj = j & 255;
        const int g0 = P(ii + P(jj)) % 12, g1 = P(ii + i1 + P(jj + j1)) % 12, g2 = P(ii + 1 + P(jj + 1)) % 12;
        return (Corner2(g0, x0, y0) + Corner2(g1, x1, y1)) + Corner2(g2, x2, y2);
    }

    float SurfaceSimplex::Sample3d(float x, float y, float z) const {
        const float skew = (x + y + z) * kSkew3;
        const int i = FastFloor(skew + x), j = FastFloor(y + skew), k = FastFloor(skew + z);
        const float unskew = static_cast<float>(i + j + k) * kUnskew3;
        const float x0 = x - (static_cast<float>(i) - unskew), y0 = y - (static_cast<float>(j) - unskew),
                    z0 = z - (static_cast<float>(k) - unskew);
        int i1, j1, k1, i2, j2, k2;
        if (y0 <= x0) {
            if (z0 <= y0) {
                i1 = 1;
                j1 = 0;
                k1 = 0;
                i2 = 1;
                j2 = 1;
                k2 = 0;
            } else if (x0 >= z0) {
                i1 = 1;
                j1 = 0;
                k1 = 0;
                i2 = 1;
                j2 = 0;
                k2 = 1;
            } else {
                i1 = 0;
                j1 = 0;
                k1 = 1;
                i2 = 1;
                j2 = 0;
                k2 = 1;
            }
        } else if (y0 < z0) {
            i1 = 0;
            j1 = 0;
            k1 = 1;
            i2 = 0;
            j2 = 1;
            k2 = 1;
        } else if (z0 <= x0) {
            i1 = 0;
            j1 = 1;
            k1 = 0;
            i2 = 1;
            j2 = 1;
            k2 = 0;
        } else {
            i1 = 0;
            j1 = 1;
            k1 = 0;
            i2 = 0;
            j2 = 1;
            k2 = 1;
        }
        const float x1 = (x0 - static_cast<float>(i1)) + kUnskew3,
                    y1 = (y0 - static_cast<float>(j1)) + kUnskew3,
                    z1 = (z0 - static_cast<float>(k1)) + kUnskew3;
        const float x2 = (x0 - static_cast<float>(i2)) + 0.33333334f,
                    y2 = (y0 - static_cast<float>(j2)) + 0.33333334f,
                    z2 = (z0 - static_cast<float>(k2)) + 0.33333334f;
        const float x3 = x0 + -1.0f + 0.5f, y3 = y0 + -1.0f + 0.5f, z3 = z0 + -1.0f + 0.5f;
        const int ii = i & 255, jj = j & 255, kk = k & 255;
        auto g = [&](int a, int b, int c) {
            return P(ii + a + P(jj + b + P(kk + c))) % 12;
        };
        const float n0 = Corner3(g(0, 0, 0), x0, y0, z0);
        const float n1 = Corner3(g(i1, j1, k1), x1, y1, z1);
        const float n2 = Corner3(g(i2, j2, k2), x2, y2, z2);
        const float n3 = Corner3(g(1, 1, 1), x3, y3, z3);
        return (((n0 + n1) + n2) + n3) * 32.0f;
    }

    void SurfaceSimplex::AddRegion(std::array<float, 256>& buffer, float originX, float originZ, float step,
                                   float amplitude) const {
        for (int zi = 0; zi < 16; zi++) {
            const float y = (static_cast<float>(zi) + originZ) * step + origin[1];
            for (int xi = 0; xi < 16; xi++) {
                const float x = (static_cast<float>(xi) + originX) * step + origin[0];
                buffer[static_cast<size_t>(zi * 16 + xi)] += Corners2d(x, y) * 70.0f * amplitude;
            }
        }
    }

    float PerlinSimplex::Sum2d(float x, float z) const {
        float sum = 0.0f, frequency = 1.0f;
        for (const auto& l : levels) {
            sum += l.Sample2d(frequency * x, frequency * z) / frequency;
            frequency *= 0.5f;
        }
        return sum;
    }

    float PerlinSimplex::Sum3d(float x, float y, float z) const {
        float sum = 0.0f, frequency = 1.0f;
        for (const auto& l : levels) {
            sum += l.Sample3d(x * frequency, y * frequency, z * frequency) / frequency;
            frequency *= 0.5f;
        }
        return sum;
    }

    std::array<float, 256> PerlinSimplex::Region(int chunkX, int chunkZ) const {
        return Region(chunkX, chunkZ, 0.125f);
    }

    std::array<float, 256> PerlinSimplex::Region(int chunkX, int chunkZ, float scale) const {
        std::array<float, 256> buffer{};
        float frequency = 1.0f;
        for (const auto& l : levels) {
            l.AddRegion(buffer, static_cast<float>(chunkX * 16), static_cast<float>(chunkZ * 16),
                        frequency * scale, 0.55f / frequency);
            frequency *= 0.5f;
        }
        return buffer;
    }

    // ---------------------------------------------------------------- data

    namespace {
        uint16_t Block(const std::string& name) {
            return BlockCatalog::Instance().DefaultBlock(name);
        }
    }

    SurfacePalette::SurfacePalette() {
        bedrock = Block("bedrock");
        stone = Block("stone");
        water = Block("water");
        lava = Block("lava");
        sand = Block("sand");
        redSand = Block("red_sand");
        suspiciousSand = Block("suspicious_sand");
        sandstone = Block("sandstone");
        redSandstone = Block("red_sandstone");
        gravel = Block("gravel");
        ice = Block("ice");
        packedIce = Block("packed_ice");
        blueIce = Block("blue_ice");
        snowBlock = Block("snow");
        coarseDirt = Block("coarse_dirt");
        grassBlock = Block("grass_block");
        hardenedClay = Block("hardened_clay");
        static const char* colors[16] = {"white", "orange", "magenta",    "light_blue", "yellow", "lime",
                                         "pink",  "gray",   "light_gray", "cyan",       "purple", "blue",
                                         "brown", "green",  "red",        "black"};
        for (int i = 0; i < 16; i++)
            terracotta[static_cast<size_t>(i)] = Block(std::string(colors[i]) + "_terracotta");
        static const char* found[7] = {
            "stone",    "granite",          "polished_granite", "diorite", "polished_diorite",
            "andesite", "polished_andesite"};
        for (int i = 0; i < 7; i++)
            foundation[static_cast<size_t>(i)] = Block(found[i]);
    }

    namespace {
        constexpr int kSeaFloorDepth = 3;
        constexpr int kPuddleDepth = 1;
        constexpr int kNoWater = static_cast<int>(0x800003e8u);

        BiomeSurface SurfaceOf(const BiomeInfo& biome, const SurfacePalette& p) {
            using Builder = BiomeSurface::Builder;
            const BiomeTraits t(biome);
            BiomeSurface s;
            s.builder = t.badlands          ? Builder::Badlands
                        : t.swamp           ? Builder::Swamp
                        : t.ocean && t.snow ? Builder::FrozenOcean
                                            : Builder::Overworld;
            s.partiallyFrozen = t.ocean && t.snow;
            s.pillars = t.name == "eroded_badlands";
            s.hasForest = t.name == "wooded_badlands";
            s.temperature = t.snow                             ? -0.2f
                            : t.name == "desert" || t.badlands ? 2.0f
                            : t.name.contains("savanna")       ? 1.2f
                            : t.name.contains("jungle")        ? 0.95f
                            : t.name.contains("taiga")         ? 0.25f
                                                               : 0.8f;
            const bool peak =
                t.name == "snowy_slopes" || t.name == "frozen_peaks" || t.name == "jagged_peaks";
            const uint16_t mud = Block("mud");
            s.materials.top = t.badlands                    ? p.redSand
                              : t.sand                      ? p.sand
                              : t.stone                     ? p.stone
                              : t.name == "mushroom_fields" ? Block("mycelium")
                              : t.name == "mangrove_swamp"  ? mud
                              : t.name.starts_with("old_growth") && t.name.contains("taiga") ? Block("podzol")
                              : peak                                                         ? p.snowBlock
                                                                                             : p.grassBlock;
            s.materials.mid = t.badlands                   ? p.hardenedClay
                              : t.sand                     ? p.sandstone
                              : t.stone                    ? p.stone
                              : t.name == "mangrove_swamp" ? mud
                                                           : Block("dirt");
            s.materials.seaFloor = t.sand ? p.sand : p.gravel;
            s.materials.foundation = p.stone;
            return s;
        }

        std::array<uint8_t, 192> GenerateBands(uint32_t seed) {
            MersenneTwister random(seed);
            std::array<uint8_t, 192> bands;
            bands.fill(16);
            auto stripe = [&](uint8_t color, int extra) {
                const int count = random.NextInt(10);
                for (int n = 0; n < std::max(count + 5, 0) + 1; n++) {
                    const int length = random.NextInt(3) + extra;
                    const int start = random.NextInt(192);
                    if (length < 0)
                        continue;
                    const int last = std::min(length, 191 - start);
                    for (int o = 0; o <= last; o++)
                        bands[static_cast<size_t>(start + o)] = color;
                }
            };
            int index = 0;
            for (;;) {
                const int gap = random.NextInt(5);
                const int position = gap + index + 1;
                if (position >= 192)
                    break;
                bands[static_cast<size_t>(position)] = 1;
                index = gap + index + 2;
                if (position == 191)
                    break;
            }
            stripe(4, 0);
            stripe(12, 1);
            stripe(14, 0);
            const int limit = random.NextInt(7);
            size_t position = 0;
            int iteration = 0;
            for (;;) {
                bands[position] = 0;
                if (position >= 2) {
                    if (random.NextBoolean())
                        bands[position - 1] = 8;
                    if (position < 191 && random.NextBoolean())
                        bands[position + 1] = 8;
                } else if (random.NextBoolean()) {
                    bands[position + 1] = 8;
                }
                const size_t step = static_cast<size_t>(random.NextInt(16));
                if (limit + 8 <= iteration)
                    break;
                iteration++;
                position += step + 4;
                if (position >= 192)
                    break;
            }
            return bands;
        }

        NormalNoise MakeNoise(const PositionalFactory& f, const char* name, int octave, int count) {
            Xoroshiro r = f.HashOf(name);
            std::vector<double> a(static_cast<size_t>(count), 1.0);
            return NormalNoise(r, octave, a);
        }

        PositionalFactory Level32Factory(int64_t seed) {
            Xoroshiro x(static_cast<int64_t>(LevelSeed32(seed)));
            return x.ForkPositional();
        }

        PerlinSimplex Seeded(uint32_t seed, int levels) {
            MersenneTwister random(seed);
            return PerlinSimplex(random, levels, false);
        }

        struct Column {
            ProtoChunk& chunk;
            int x, z;
            uint16_t Get(int y) const {
                return chunk.Get(x, y, z);
            }
            void Set(int y, uint16_t b) {
                chunk.Set(x, y, z, b);
            }
            uint16_t GetLocal(int y) const {
                return Get(y + chunk.minY);
            }
            void SetLocal(int y, uint16_t b) {
                Set(y + chunk.minY, b);
            }
            int MaxY() const {
                return chunk.minY + chunk.height - 1;
            }
        };

        struct DefaultColumn {
            int startY, lowerBound, runDepth;
            Materials materials;
            float temperature;
        };

        void SolidifyAbove(const SurfacePalette& p, Column& c, int y, uint16_t foundation) {
            const int above = y + 1;
            if (above > c.MaxY())
                return;
            const uint16_t b = c.Get(above);
            if (b == p.sand)
                c.Set(above, p.sandstone);
            else if (b == p.redSand)
                c.Set(above, p.redSandstone);
            else if (b == p.gravel)
                c.Set(above, foundation);
        }

        void BuildDefault(const SurfacePalette& p, Column& c, const DefaultColumn& spec,
                          MersenneTwister& random) {
            const Materials& m = spec.materials;
            const uint16_t foundation = m.foundation;
            uint16_t topVar = m.top, midVar = m.mid;
            int run = -1;
            int water = kNoWater;
            for (int y = spec.startY; y >= spec.lowerBound + 1; y--) {
                const uint16_t block = c.Get(y);
                if (block == p.bedrock)
                    continue;
                if (run >= 0 && (block == p.air || p.IsLiquid(block)))
                    SolidifyAbove(p, c, y, foundation);
                if (block == p.air) {
                    run = -1;
                    water = kNoWater;
                    continue;
                }
                const int waterLevel = water;
                if (!p.IsFoundation(block)) {
                    if (p.IsLiquid(block) || block == p.packedIce || block == p.blueIce)
                        water = std::max(water, y + 1);
                    continue;
                }
                if (run == -1) {
                    uint16_t topNext, midNext;
                    if (spec.runDepth > 0) {
                        const bool inRange = !(y < waterLevel - 4 || y > waterLevel + 1);
                        topNext = inRange ? m.top : topVar;
                        midNext = inRange ? m.mid : midVar;
                    } else {
                        topNext = p.air;
                        midNext = foundation;
                    }
                    if (y < waterLevel && topNext == p.air)
                        topNext = spec.temperature < 0.15f ? p.ice : p.water;
                    run = spec.runDepth;
                    if (y >= waterLevel - 1) {
                        c.Set(y, topNext);
                        midVar = midNext;
                        topVar = topNext;
                    } else if (y < waterLevel - (kSeaFloorDepth + spec.runDepth) ||
                               y == spec.lowerBound + 1) {
                        c.Set(y, m.seaFloor);
                        midVar = foundation;
                        topVar = p.air;
                    } else {
                        c.Set(y, midNext);
                        midVar = midNext;
                        topVar = topNext;
                    }
                } else if (run > 0) {
                    c.Set(y, midVar);
                    run--;
                    if (run == 0 && p.IsSand(midVar)) {
                        run = random.NextInt(4) + std::max(y - waterLevel, 0);
                        midVar = p.sandstone;
                    }
                } else {
                    c.Set(y, foundation);
                }
            }
        }
    }

    struct SurfacePass::Site {
        const BiomeSurface& surface;
        Column column;
        int x, z;
        int top, lowerBound, seaLevel;
        float temperature, depth;
    };

    SurfacePass::SurfacePass(int64_t seed, const PositionalFactory& factory)
        : depth([&] {
              Xoroshiro r = factory.HashOf("minecraft:surface");
              return PerlinSimplex(r, 4, true);
          }()),
          swamp(Seeded(static_cast<uint32_t>(LevelSeed32(seed)), 2)), frozenMajor(Seeded(3456, 3)),
          frozenMinor(Seeded(2345, 1)),
          icebergSurface(MakeNoise(Level32Factory(seed), "minecraft:iceberg_surface", -6, 3)),
          icebergPillar(MakeNoise(Level32Factory(seed), "minecraft:iceberg_pillar", -6, 4)),
          icebergRoof(MakeNoise(Level32Factory(seed), "minecraft:iceberg_pillar_roof", -3, 1)),
          icebergFactory(Level32Factory(seed)),
          clayBandsOffset(MakeNoise(Level32Factory(seed), "minecraft:clay_bands_offset", -8, 1)),
          badlandsSurface(MakeNoise(Level32Factory(seed), "minecraft:badlands_surface", -6, 3)),
          badlandsPillar(MakeNoise(Level32Factory(seed), "minecraft:badlands_pillar", -2, 4)),
          badlandsRoof(MakeNoise(Level32Factory(seed), "minecraft:badlands_pillar_roof", -8, 1)),
          bands(GenerateBands(static_cast<uint32_t>(LevelSeed32(seed)))) {
        for (int i = 0; i < kBiomeTableSize; i++)
            if (kBiomeTable[i].generated)
                biomes[static_cast<size_t>(kBiomeTable[i].id)] = SurfaceOf(kBiomeTable[i], palette);
    }

    float SurfacePass::TemperatureAt(const BiomeSurface& surface, int x, int z) const {
        if (!surface.partiallyFrozen)
            return surface.temperature;
        const float fx = static_cast<float>(x), fz = static_cast<float>(z);
        const float major = frozenMajor.Sum2d(fx * 0.05f, fz * 0.05f);
        const float minor = frozenMinor.Sum2d(fx * 0.2f, fz * 0.2f);
        const bool thawed = major + minor < 0.3f && frozenMinor.Sum2d(fx * 0.09f, fz * 0.09f) < 0.8f;
        return thawed ? 0.2f : surface.temperature;
    }

    void SurfacePass::Build(const BedrockTerrain& terrain, ProtoChunk& chunk, const BiomeVolume& volume,
                            const SurfaceWindow& preliminary) const {
        const int minY = chunk.minY, maxY = chunk.minY + chunk.height - 1;
        const int seaLevel = terrain.SeaLevel();
        const std::array<float, 256> depthRegion = depth.Region(chunk.x, chunk.z);
        MersenneTwister random = ChunkRandom(chunk.x, chunk.z);
        for (int lx = 0; lx < 16; lx++)
            for (int lz = 0; lz < 16; lz++) {
                const int layers = random.NextInt(4) + 2;
                for (int o = 0; o < layers; o++)
                    chunk.Set(lx, minY + o, lz, palette.bedrock);
            }
        for (int lx = 0; lx < 16; lx++)
            for (int lz = 0; lz < 16; lz++) {
                const int top = chunk.tops[static_cast<size_t>((lz << 4) | lx)];
                const BiomeSurface& surface = biomes[static_cast<size_t>(volume.IdAt(lx, top, lz))];
                if (surface.builder == BiomeSurface::Builder::None)
                    continue;
                const int x = chunk.MinX() + lx, z = chunk.MinZ() + lz;
                const int prelim = preliminary.At(x >> 2, z >> 2);
                Site site{surface,
                          {chunk, lx, lz},
                          x,
                          z,
                          top,
                          prelim == kSurfaceNotFound ? minY : std::min(std::max(prelim - 8, minY), maxY),
                          seaLevel,
                          TemperatureAt(surface, x, z),
                          depthRegion[static_cast<size_t>(lz * 16 + lx)]};
                const auto buildDefault = [&] {
                    const int runDepth = SatCast(random.NextFloat() * 0.25f + (site.depth / 3.0f + 3.0f));
                    const DefaultColumn spec{std::min(maxY, top), site.lowerBound, runDepth,
                                             surface.materials, site.temperature};
                    BuildDefault(palette, site.column, spec, random);
                };
                switch (surface.builder) {
                case BiomeSurface::Builder::Swamp:
                    if (swamp.Sum2d(static_cast<float>(x) * 0.25f, static_cast<float>(z) * 0.25f) > 0.0f &&
                        top <= seaLevel)
                        for (int y = top - 1; y >= seaLevel - kPuddleDepth; y--)
                            if (site.column.Get(y) != palette.water) {
                                site.column.Set(y, palette.water);
                                break;
                            }
                    buildDefault();
                    break;
                case BiomeSurface::Builder::FrozenOcean:
                    if (BuildIceberg(site))
                        buildDefault();
                    break;
                case BiomeSurface::Builder::Badlands:
                    BuildBadlands(site, random);
                    break;
                default:
                    buildDefault();
                }
            }
    }

    // False away from icebergs.
    bool SurfacePass::BuildIceberg(Site& site) const {
        Column& column = site.column;
        const ProtoChunk& chunk = column.chunk;
        const int minY = chunk.minY, top = site.top;
        const float fx = static_cast<float>(site.x), fz = static_cast<float>(site.z), temp = site.temperature;
        const float sv = std::fabs(icebergSurface.Value(fx, 0.0f, fz) * 8.25f);
        const float pv = icebergPillar.Value(fx * 1.28f, 0.0f, fz * 1.28f) * 15.0f;
        const float d = sv < pv ? sv : pv;
        if (!(d > 1.8f))
            return false;
        const int sea = site.seaLevel - minY;
        const float roof = std::fabs(icebergRoof.Value(fx * 1.17f, 0.0f, fz * 1.17f) * 1.5f) * 40.0f;
        float height = d * d * 1.2f;
        const float ceiling = std::ceil(roof) + 14.0f;
        if (ceiling <= height)
            height = ceiling;
        if (temp > 0.1f)
            height += -2.0f;
        const bool solid = 2.0f < height;
        const float underwater = solid ? (static_cast<float>(sea) - height) - 7.0f : 0.0f;
        const float topF = solid ? static_cast<float>(sea) + height : 0.0f;
        Xoroshiro r = icebergFactory.AtWide(site.x, 0, site.z);
        const int maxSnow = r.NextInt(4) + 2;
        const int snowFloor = r.NextInt(10) + sea + 18;
        const float hmLocal = static_cast<float>(top - minY);
        const float start = topF + 1.0f;
        const int first = SatCast(hmLocal <= start ? start : hmLocal);
        const int lower = site.lowerBound - minY;
        const int topLimit = SatCast(topF), underwaterLimit = SatCast(underwater);
        int snowCount = 0;
        for (int y = first; y >= lower; y--) {
            if (y >= chunk.height)
                continue;
            const uint16_t b = column.GetLocal(y);
            bool placed = false;
            if (b == palette.air && y < topLimit)
                placed = r.NextFloat() > 0.01f;
            else if (underwater != 0.0f && b == palette.water && underwaterLimit < y && y < sea)
                placed = r.NextFloat() > 0.15f;
            if (!placed)
                continue;
            if (maxSnow < snowCount || y <= snowFloor) {
                column.SetLocal(y, palette.packedIce);
            } else {
                column.SetLocal(y, palette.snowBlock);
                snowCount++;
            }
        }
        return true;
    }

    void SurfacePass::BuildBadlands(Site& site, MersenneTwister& random) const {
        Column& column = site.column;
        const BiomeSurface& surface = site.surface;
        const Materials& materials = surface.materials;
        const ProtoChunk& chunk = column.chunk;
        const int minY = chunk.minY;
        const float fx = static_cast<float>(site.x), fz = static_cast<float>(site.z);
        float pillarTop = 0.0f;
        if (surface.pillars) {
            const float sv = std::fabs(badlandsSurface.Value(fx, 0.0f, fz) * 8.25f);
            const float pv = badlandsPillar.Value(fx * 0.2f, 0.0f, fz * 0.2f) * 15.0f;
            const float d = pv <= sv ? pv : sv;
            if (0.0f < d) {
                const float roof = std::fabs(badlandsRoof.Value(fx * 0.75f, 0.0f, fz * 0.75f) * 1.5f) * 50.0f;
                float t = d * d * 2.5f;
                const float ceiling = std::ceil(roof) + 24.0f;
                if (ceiling <= t)
                    t = ceiling;
                pillarTop = t + 64.0f;
            }
        }
        const float depthThird = site.depth / 3.0f;
        const float randomValue = random.NextFloat();
        const float cosine = std::cos(3.14159274101257324f * depthThird);
        const int height = chunk.height;
        const int lower = site.lowerBound - minY;
        const int sea = site.seaLevel - minY;
        bool liquidTop = false;
        for (int y = height; y >= lower + 1; y--) {
            const uint16_t b = column.GetLocal(y - 1);
            if (palette.IsLiquid(b)) {
                liquidTop = true;
                break;
            }
            if (b != palette.air)
                break;
        }
        if (liquidTop)
            return;
        const int runDepth = SatCast(randomValue * 0.25f + (depthThird + 3.0f));
        const int bandOffset = SatCast(std::round(clayBandsOffset.Value(fx, 0.0f, fz) * 4.0f));
        auto bandColor = [&](int y) -> uint8_t {
            int i = (y + 192 + bandOffset) % 192;
            if (i < 0)
                i += 192;
            return bands[static_cast<size_t>(i)];
        };
        auto colored = [&](uint8_t band) {
            return band < 16 ? palette.terracotta[band] : palette.hardenedClay;
        };
        const int pillarFloor =
            SatCast(pillarTop) - (pillarTop < static_cast<float>(SatCast(pillarTop)) ? 1 : 0) - minY;
        int run = -1, count = 0;
        uint16_t midVar = materials.mid;
        bool inSand = false, stop = false;
        for (int y = height - 1; y >= lower; y--) {
            uint16_t b = column.GetLocal(y);
            if (b == palette.bedrock)
                break;
            const bool wasAir = b == palette.air;
            const bool filled = y <= pillarFloor && !stop && wasAir;
            if (filled) {
                b = palette.stone;
                column.SetLocal(y, b);
                stop = false;
            } else {
                stop = stop || !wasAir;
            }
            if (count >= 15)
                continue;
            if (b == palette.air) {
                run = -1;
            } else if (b == palette.stone) {
                if (run == -1) {
                    const uint16_t candidate = sea + 1 < y ? midVar : materials.mid;
                    if (sea - 4 <= y)
                        midVar = candidate;
                    if (runDepth < 1)
                        midVar = materials.foundation;
                    run = std::max(y - sea, 0) + runDepth;
                    inSand = false;
                    uint16_t placed;
                    if (y < sea - 1) {
                        placed = midVar == palette.terracotta[0] ? palette.terracotta[1] : midVar;
                    } else if (!surface.hasForest || y <= sea + 33 + runDepth * 2) {
                        if (y <= sea + 10 + runDepth) {
                            inSand = true;
                            placed = materials.top;
                        } else {
                            const bool inBands = y <= sea + 192 && sea < y;
                            const uint8_t band = inBands && cosine <= 0.0f ? bandColor(y)
                                                 : inBands                 ? uint8_t(16)
                                                                           : uint8_t(1);
                            placed = colored(band);
                        }
                    } else {
                        placed = cosine <= 0.0f ? palette.grassBlock : palette.coarseDirt;
                    }
                    column.SetLocal(y, placed);
                } else if (run > 0) {
                    run--;
                    column.SetLocal(y, inSand ? palette.terracotta[1] : colored(bandColor(y)));
                }
                if (!filled)
                    count++;
            }
        }
    }
}
