#include "world/level/levelgen/end/EndBackend.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/end/EndGen.hpp"
#include "world/level/levelgen/GeneratorBiomes.hpp"
#include "world/level/levelgen/Columns.hpp"

#include <openssl/evp.h>

#include <limits>

namespace perlin::server::theend {
    namespace {
        // The blur of biome borders is seeded by a hash of the world seed.
        uint64_t BlurSeed(int64_t seed) {
            std::array<uint8_t, 8> in;
            for (size_t i = 0; i < in.size(); ++i) {
                in[i] = static_cast<uint8_t>(static_cast<uint64_t>(seed) >> (8 * i));
            }
            std::array<uint8_t, EVP_MAX_MD_SIZE> digest{};
            unsigned int length = 0;
            EVP_Digest(in.data(), in.size(), digest.data(), &length, EVP_sha256(), nullptr);
            uint64_t out = 0;
            for (size_t i = 8; i-- > 0;) {
                out = (out << 8) | digest[i];
            }
            return out;
        }

        // The chunk whose biome a position has: that of the nearest of the eight cells of four blocks around
        // it, each moved a little.
        std::pair<int, int> BlurredChunk(uint64_t seed, int x, int y, int z) {
            const auto next = [](uint64_t r, uint64_t add) {
                return r * (r * 6364136223846793005ull + 1442695040888963407ull) + add;
            };
            const auto shift = [](uint64_t r) {
                return (static_cast<double>((r >> 24) & 1023) / 1024.0 - 0.5) * 0.9;
            };
            std::pair<int, int> chunk;
            double nearest = std::numeric_limits<double>::infinity();
            for (int corner = 0; corner < 8; ++corner) {
                const std::array<int, 3> side{corner >> 2 & 1, corner >> 1 & 1, corner & 1};
                std::array<int, 3> cell;
                std::array<double, 3> offset;
                for (size_t i = 0; i < 3; ++i) {
                    const int at = std::array{x, y, z}[i] - 2;
                    cell[i] = (at >> 2) + side[i];
                    offset[i] = static_cast<double>(at & 3) / 4.0 - side[i];
                }
                uint64_t r = seed;
                for (int i = 0; i < 6; ++i) {
                    r = next(r,
                             static_cast<uint64_t>(static_cast<int64_t>(cell[static_cast<size_t>(i % 3)])));
                }
                const double dx = offset[0] + shift(r);
                r = next(r, seed);
                const double dy = offset[1] + shift(r);
                r = next(r, seed);
                const double dz = offset[2] + shift(r);
                if (const double distance = dz * dz + dy * dy + dx * dx; distance < nearest) {
                    nearest = distance;
                    chunk = {cell[0] >> 2, cell[2] >> 2};
                }
            }
            return chunk;
        }
    }

    EndBackend::EndBackend(const ServerConfig& config)
        : seed(static_cast<int64_t>(config.seed)), density(seed),
          endStone(BlockCatalog::Instance().DefaultBlock("end_stone")),
          center(GeneratorBiomeIndex("the_end")), highlands(GeneratorBiomeIndex("end_highlands")),
          midlands(GeneratorBiomeIndex("end_midlands")), islands(GeneratorBiomeIndex("small_end_islands")),
          barrens(GeneratorBiomeIndex("end_barrens")) {}

    int EndBackend::BiomeOf(int chunkX, int chunkZ, const IslandField& field) const {
        const int64_t x = chunkX, z = chunkZ;
        if (x * x + z * z <= 4096) {
            return center;
        }
        const float height = (field.Height(chunkX * 2 + 1, chunkZ * 2 + 1) - 8.0f) / 128.0f;
        return height > 0.25f       ? highlands
               : height >= -0.0625f ? midlands
               : height < -0.21875f ? islands
                                    : barrens;
    }

    void EndBackend::Generate(std::span<const ChunkPos> positions, std::span<ChunkColumn> out) {
        std::vector<float> densities(16 * 16 * kTerrainHeight);
        std::vector<uint16_t> blocks(densities.size());
        for (size_t n = 0; n < positions.size() && n < out.size(); ++n) {
            const auto [cx, cz] = positions[n];
            const IslandField field = density.Islands(cx, cz, cx + 1, cz + 1);
            density.Fill(cx, cz, field, std::span<float, 16 * 16 * kTerrainHeight>(densities));
            std::ranges::transform(densities, blocks.begin(), [&](float d) {
                return d > 0.0f ? endStone : BlockRegistry::kAir;
            });
            StoreColumns(blocks, kTerrainHeight, out[n]);

            const int biome = BiomeOf(cx, cz, field);
            const uint8_t id = kGeneratorBiomes[static_cast<size_t>(biome)].id;
            for (int x = 0; x < 16; ++x) {
                for (int z = 0; z < 16; ++z) {
                    out[n].SetBiome(x, z, static_cast<uint8_t>(biome), id);
                }
            }
            for (int section = 0; section < kSections; ++section) {
                out[n].FillBlockBiomes(section, id);
            }
        }
    }

    void EndBackend::Decorate(ChunkPos pos, const ChunkColumn* const region[], ChunkColumn& out) const {
        theend::Decorate(seed, pos.x, pos.z, region, out, density);
    }

    bool EndBackend::LocateBiome(int biome, int fromX, int fromZ, int radius, const std::atomic<bool>& cancel,
                                 int& x, int& y, int& z) {
        const uint64_t blur = BlurSeed(seed);
        const auto found = SearchRings(fromX, fromZ, radius, 16, cancel, [&](int px, int pz) {
            const auto [cx, cz] = BlurredChunk(blur, px, 60, pz);
            return BiomeOf(cx, cz, density.Islands(cx, cz, cx, cz)) == biome;
        });
        if (!found) {
            return false;
        }
        x = found->first;
        y = 60;
        z = found->second;
        return true;
    }
}
