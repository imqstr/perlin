#include "world/level/levelgen/bedrock/BiomeVolume.hpp"

#include <algorithm>
#include <limits>

namespace perlin::server::bedrock {

    namespace {
        constexpr int kSteps[8][3] = {{0, 0, 0}, {0, 0, 1}, {0, 1, 0}, {0, 1, 1},
                                      {1, 0, 0}, {1, 0, 1}, {1, 1, 0}, {1, 1, 1}};

        std::array<float, 3> Jitter(int32_t levelSeed, int x, int y, int z) {
            const int x8 = x >> 3, y8 = y >> 3, z8 = z >> 3;
            const int64_t mixed =
                static_cast<int64_t>(static_cast<int32_t>((static_cast<uint32_t>(x8) * 3129871u) ^
                                                          static_cast<uint32_t>(y8))) ^
                static_cast<int64_t>(static_cast<uint64_t>(static_cast<int64_t>(z8)) * 116129781ull);
            const uint64_t hashed =
                (static_cast<uint64_t>(mixed) * 42317861ull + 11ull) * static_cast<uint64_t>(mixed) >> 16;
            uint64_t state =
                hashed ^ static_cast<uint64_t>(static_cast<uint32_t>(levelSeed)) ^ 0x5DEECE66Dull;
            std::array<float, 3> out{};
            for (float& o : out) {
                state = state * 0x5DEECE66Dull + 0xBull;
                o = (static_cast<float>((state >> 24) & 0xFFFFFFull) * 5.9604645e-08f - 0.5f) * 0.9f;
            }
            return out;
        }

        struct Cell {
            bool uniform;
            int corners[8];
            std::array<float, 3> jitters[8];
        };

        int Nearest(const Cell& c, float fx, float fy, float fz) {
            int best = 0;
            float bestDistance = std::numeric_limits<float>::infinity();
            for (int corner = 0; corner < 8; corner++) {
                const auto& j = c.jitters[corner];
                const float ax = (fx - static_cast<float>(kSteps[corner][0])) + j[0];
                const float ay = j[1] + (fy - static_cast<float>(kSteps[corner][1]));
                const float az = j[2] + (fz - static_cast<float>(kSteps[corner][2]));
                const float d = az * az + ay * ay + ax * ax;
                if (d < bestDistance) {
                    best = corner;
                    bestDistance = d;
                }
            }
            return c.corners[best];
        }

        // Nearest for the 8x8x8 blocks of a cell, by (y << 8) | (z << 4) | x.
        void FillNearest(const Cell& c, uint8_t* out) {
            constexpr size_t kBlocks = 8, kCorners = 8;
            // The squared way to each corner along one axis, for every block along it.
            float alongX[kBlocks][kCorners], alongY[kBlocks][kCorners], alongZ[kBlocks][kCorners];
            for (size_t block = 0; block < kBlocks; block++) {
                const float f = static_cast<float>(block) * 0.125f;
                for (size_t corner = 0; corner < kCorners; corner++) {
                    const auto& j = c.jitters[corner];
                    const float ax = (f - static_cast<float>(kSteps[corner][0])) + j[0];
                    const float ay = j[1] + (f - static_cast<float>(kSteps[corner][1]));
                    const float az = j[2] + (f - static_cast<float>(kSteps[corner][2]));
                    alongX[block][corner] = ax * ax;
                    alongY[block][corner] = ay * ay;
                    alongZ[block][corner] = az * az;
                }
            }
            for (size_t y = 0; y < kBlocks; y++)
                for (size_t z = 0; z < kBlocks; z++) {
                    float across[kCorners];
                    for (size_t corner = 0; corner < kCorners; corner++)
                        across[corner] = alongZ[z][corner] + alongY[y][corner];
                    for (size_t x = 0; x < kBlocks; x++) {
                        size_t best = 0;
                        float bestDistance = across[0] + alongX[x][0];
                        for (size_t corner = 1; corner < kCorners; corner++) {
                            const float d = across[corner] + alongX[x][corner];
                            best = d < bestDistance ? corner : best;
                            bestDistance = d < bestDistance ? d : bestDistance;
                        }
                        out[(y << 8) | (z << 4) | x] = static_cast<uint8_t>(c.corners[best]);
                    }
                }
        }
    }

    int BiomeVolume::ResolvePoint(int32_t levelSeed, int x, int y, int z,
                                  const std::function<int(int, int, int)>& sample) {
        const int ox = (x >> 3) * 8, oy = (y >> 3) * 8, oz = (z >> 3) * 8;
        Cell c{};
        for (int i = 0; i < 8; ++i) {
            const int sx = ox + kSteps[i][0] * 8, sy = oy + kSteps[i][1] * 8, sz = oz + kSteps[i][2] * 8;
            c.corners[i] = sample(sx, sy, sz);
        }
        if (std::all_of(c.corners, c.corners + 8, [&](int v) {
                return v == c.corners[0];
            }))
            return c.corners[0];
        for (int i = 0; i < 8; ++i)
            c.jitters[i] =
                Jitter(levelSeed, ox + kSteps[i][0] * 8, oy + kSteps[i][1] * 8, oz + kSteps[i][2] * 8);
        return Nearest(c, (x - ox) * .125f, (y - oy) * .125f, (z - oz) * .125f);
    }

    BiomeVolume BiomeVolume::Resolve(const std::vector<int>& samples, int32_t levelSeed, int chunkX,
                                     int chunkZ, int minY, int height) {
        const int levels = SampleLevels(height);
        const int ox = (chunkX << 4) - 8, oy = minY - 8, oz = (chunkZ << 4) - 8;
        auto cellOf = [&](int xc, int zc, int yc) {
            Cell c{};
            for (int i = 0; i < 8; i++)
                c.corners[i] = samples[static_cast<size_t>(
                    SampleIndex(xc + kSteps[i][0], zc + kSteps[i][2], yc + kSteps[i][1], levels))];
            c.uniform = std::all_of(c.corners, c.corners + 8, [&](int v) {
                return v == c.corners[0];
            });
            if (!c.uniform)
                for (int i = 0; i < 8; i++)
                    c.jitters[i] = Jitter(levelSeed, ox + (xc + kSteps[i][0]) * 8,
                                          oy + (yc + kSteps[i][1]) * 8, oz + (zc + kSteps[i][2]) * 8);
            return c;
        };
        BiomeVolume v;
        v.minY = minY;
        for (int section = 0; section < height / 16; section++) {
            Cell cells[8];
            for (int i = 0; i < 8; i++) {
                const int hx = (i >> 2) & 1, hy = i & 1, hz = (i >> 1) & 1;
                cells[i] = cellOf(hx + 1, hz + 1, section * 2 + hy + 1);
            }
            Section s;
            const bool allSame = std::all_of(cells, cells + 8, [&](const Cell& c) {
                return c.uniform && c.corners[0] == cells[0].corners[0];
            });
            if (allSame) {
                s.id = cells[0].corners[0];
                v.sections.push_back(std::move(s));
                continue;
            }
            s.uniform = false;
            s.cells.assign(4096, 0);
            for (int i = 0; i < 8; i++) {
                const int hx = (i >> 2) & 1, hy = i & 1, hz = (i >> 1) & 1;
                uint8_t* out = s.cells.data() + ((hy << 11) | (hz << 7) | (hx << 3));
                if (!cells[i].uniform) {
                    FillNearest(cells[i], out);
                    continue;
                }
                for (int ly = 0; ly < 8; ly++)
                    for (int lz = 0; lz < 8; lz++)
                        std::fill_n(out + ((ly << 8) | (lz << 4)), 8,
                                    static_cast<uint8_t>(cells[i].corners[0]));
            }
            v.sections.push_back(std::move(s));
        }
        return v;
    }

    int BiomeVolume::IdAt(int x, int y, int z) const {
        const int ry = std::clamp(y - minY, 0, static_cast<int>(sections.size()) * 16 - 1);
        const Section& s = sections[static_cast<size_t>(ry >> 4)];
        if (s.uniform)
            return s.id;
        return s.cells[static_cast<size_t>(((ry & 15) << 8) | (std::clamp(z, 0, 15) << 4) |
                                           std::clamp(x, 0, 15))];
    }

    const uint8_t* BiomeVolume::MixedAt(int y) const {
        const int ry = std::clamp(y - minY, 0, static_cast<int>(sections.size()) * 16 - 1);
        const Section& s = sections[static_cast<size_t>(ry >> 4)];
        return s.uniform ? nullptr : s.cells.data();
    }
}
