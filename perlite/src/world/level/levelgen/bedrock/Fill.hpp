#pragma once
// From noise to blocks: the corner columns of a chunk (terrain density plus the noodle-cave and ore-vein
// noises at each cell corner), the aquifer, and the fill that interpolates them into stone, deepslate, ore
// veins, water and lava.

#include "world/level/levelgen/bedrock/Terrain.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace perlin::server::bedrock {

    // Block ids the generator uses, resolved once from the block catalog.
    struct GenBlocks {
        uint16_t air = 0, stone, deepslate, water, lava, bedrock, copperOre, rawCopper, granite,
                 deepslateIronOre, rawIron, tuff;
        static const GenBlocks& Get();
    };

    // A chunk while it is generated: dense block ids bottom up, and the height above the highest solid block.
    struct ProtoChunk {
        int x = 0, z = 0;
        int minY = -64, height = 384;
        std::vector<uint16_t> blocks; // (y - minY) * 256 + (lz << 4 | lx)
        std::array<int16_t, 256> tops{};
        ProtoChunk(int x, int z, int minY, int height)
            : x(x), z(z), minY(minY), height(height), blocks(static_cast<size_t>(height) * 256, 0) {
            tops.fill(static_cast<int16_t>(minY));
        }
        uint16_t Get(int lx, int y, int lz) const {
            return y < minY || y >= minY + height
                       ? 0
                       : blocks[static_cast<size_t>(y - minY) * 256 + static_cast<size_t>((lz << 4) | lx)];
        }
        void Set(int lx, int y, int lz, uint16_t b) {
            if (y < minY || y >= minY + height)
                return;
            blocks[static_cast<size_t>(y - minY) * 256 + static_cast<size_t>((lz << 4) | lx)] = b;
        }
        int MinX() const {
            return x * 16;
        }
        int MinZ() const {
            return z * 16;
        }
    };

    struct Corner {
        float main = 0, noodle = 1, noodleThickness = 1, noodleRidgeA = 1, noodleRidgeB = 1, veinToggle = 1,
              veinA = 1, veinB = 1;
    };

    // Corners of one chunk's 4x4 cell columns (the west and north faces of its cells).
    struct CornerColumns {
        std::vector<Corner> corners; // ((cz * 4 + cx) * levels + cy)
        int levels = 0;
        const Corner* Column(int cx, int cz) const {
            return corners.data() + static_cast<size_t>((cz * 4 + cx) * levels);
        }
    };

    // The 5x5 corner columns a chunk interpolates between: its own and the first column of its east, south and
    // south-east neighbours.
    class NoiseChunk {
    public:
        using Columns = std::shared_ptr<const CornerColumns>;
        NoiseChunk(Columns own, Columns east, Columns south, Columns southEast);
        const Corner& At(int cx, int cy, int cz) const {
            return columns[static_cast<size_t>(cz * 5 + cx)][cy];
        }

    private:
        std::array<Columns, 4> parts;
        std::array<const Corner*, 25> columns;
    };

    struct BufferNoises {
        explicit BufferNoises(const PositionalFactory& factory);
        NormalNoise noodle, noodleThickness, noodleRidgeA, noodleRidgeB, veininess, veinA, veinB;
    };

    // The corners at one x and z after the other.
    class BufferColumn {
    public:
        explicit BufferColumn(const BufferNoises& noises);
        void MoveTo(float x, float z);
        Corner At(float density, float y);

    private:
        NoiseColumn noodle, noodleThickness, noodleRidgeA, noodleRidgeB, veininess, veinA, veinB;
    };

    CornerColumns MakeCornerColumns(const BedrockTerrain& terrain, const BufferNoises& noises, int chunkX,
                                    int chunkZ);

    // Preliminary surface heights by quart (four blocks), for a chunk and five around it.
    class SurfaceWindow {
    public:
        static constexpr int kReach = 5;
        static constexpr int kSide = (2 * kReach + 1) * 4;
        // The heights of one chunk, x then z.
        using Tile = std::array<int16_t, 16>;

        template <class TileAt>
        SurfaceWindow(int chunkX, int chunkZ, TileAt&& tileAt)
            : originX((chunkX - kReach) * 4), originZ((chunkZ - kReach) * 4) {
            for (int tx = 0; tx <= 2 * kReach; ++tx) {
                for (int tz = 0; tz <= 2 * kReach; ++tz) {
                    const std::shared_ptr<const Tile> tile =
                        tileAt(chunkX - kReach + tx, chunkZ - kReach + tz);
                    for (int x = 0; x < 4; ++x) {
                        std::copy_n(tile->begin() + x * 4, 4,
                                    heights.begin() + (tx * 4 + x) * kSide + tz * 4);
                    }
                }
            }
        }
        int At(int quartX, int quartZ) const {
            return heights[static_cast<size_t>((quartX - originX) * kSide + (quartZ - originZ))];
        }

    private:
        int originX, originZ;
        std::array<int16_t, static_cast<size_t>(kSide* kSide)> heights;
    };

    struct AquiferNoises {
        explicit AquiferNoises(const PositionalFactory& root);
        NormalNoise barrier, floodedness, spread, lava;
        PositionalFactory factory;
    };

    class AquiferSampler;

    class TerrainFill {
    public:
        TerrainFill(const PositionalFactory& root, const GenBlocks& blocks);
        // Fills chunk (all air) from the noise.
        void Run(const BedrockTerrain& terrain, const NoiseChunk& noise, AquiferSampler& aquifer,
                 ProtoChunk& chunk) const;

    private:
        uint16_t DefaultBlock(int x, int y, int z) const;
        template <class Ridges>
        uint16_t VeinBlock(float veininess, Ridges&& ridges, int x, int y, int z, uint16_t fallback) const;
        struct Vein {
            int minY, maxY;
            uint16_t ore, raw, filler;
        };
        const GenBlocks& blocks;
        Vein copper, iron;
        PositionalFactory depth, ore;
        NormalNoise oreGap;
    };

    // The aquifer of one chunk: which fluid fills air below which level, and the barrier between differing
    // neighbouring fluids. Also used by the carvers.
    class AquiferSampler {
    public:
        struct Substance {
            int level;
            bool lava;
            float barrier;
        };
        AquiferSampler(const AquiferNoises& noises, const BedrockTerrain& terrain,
                       const SurfaceWindow& surface, int chunkX, int chunkZ);
        // Everything from here up is out of the reach of water.
        int DryAbove() const {
            return dryAbove;
        }
        Substance At(int x, int y, int z);

    private:
        struct GridPoint {
            int x, y, z;
        };
        struct Status {
            int level;
            bool lava;
        };
        size_t Slot(int gx, int gy, int gz) const;
        GridPoint Point(size_t slot, int gx, int gy, int gz);
        Status StatusOf(size_t slot);
        Status Compute(GridPoint p);
        float Pressure(int x, int y, int z, Status a, Status b, std::optional<float>& noise) const;

        const AquiferNoises& noises;
        const BedrockTerrain& terrain;
        const SurfaceWindow& surface;
        int chunkX, chunkZ;
        std::vector<std::optional<GridPoint>> points;
        std::vector<std::optional<Status>> statuses;
        int dryAbove, gridMinLevel, gridLevels;
        struct {
            std::optional<std::array<int, 3>> key;
            std::optional<std::pair<int, int>> column;
            std::array<size_t, 12> slots{};
            std::array<GridPoint, 12> points{};
            std::array<int32_t, 12> heights{}, horizontal{};
        } nearby;
    };

    inline int FloorDiv(int a, int b) {
        const int q = a / b;
        return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
    }
}
