#pragma once
// The Bedrock overworld noise router: climate noises, the terrain splines, the blended base noise and the
// cave noises, evaluated on the 4x8x4 cell grid in single precision.

#include "world/level/levelgen/bedrock/OverworldNoise.hpp"
#include "world/level/levelgen/bedrock/Spline.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace perlin::server::bedrock {

    inline constexpr int kSeaLevel = 63;
    inline constexpr float kGlobalOffset = -0.50375f;

    struct DimensionDefinition {
        int minY = -64;
        int height = 384;
        int Top() const {
            return minY + height;
        }
    };

    using ClimatePoint = std::array<int64_t, 6>;

    struct ClimateColumn {
        float temperature, humidity, continents, erosion, weirdness, offset;
        ClimatePoint Point(int y) const;
    };

    struct CaveNoises {
        explicit CaveNoises(const PositionalFactory& factory);
        NormalNoise pillar, pillarRareness, pillarThickness, spaghetti2d, spaghetti2dElevation,
            spaghetti2dModulator, spaghetti2dThickness, spaghetti3d1, spaghetti3d2, spaghetti3dRarity,
            spaghetti3dThickness, spaghettiRoughness, spaghettiRoughnessModulator, caveEntrance, caveLayer,
            caveCheese;
    };

    // The caves at one x and z after the other.
    class CaveColumn {
    public:
        explicit CaveColumn(const CaveNoises& noises);
        void MoveTo(float x, float z);
        float Density(float y, float density);

    private:
        // A noise that is stretched by a factor that depends on the height.
        class Stretched {
        public:
            explicit Stretched(const NormalNoise& noise) : column(noise) {}
            void MoveTo(float x, float z);
            float Value(float inverse, float y);

        private:
            NoiseColumn column;
            float x = 0, z = 0;
            std::optional<float> stretch;
        };
        float Roughness(float y);
        float Spaghetti3d(float y);
        float Entrance(float y);
        float Cheese(float y, float density);
        float Spaghetti2d(float y);
        float Pillar(float y);
        NoiseColumn pillar, pillarRareness, pillarThickness, spaghetti2dElevation, spaghetti2dModulator,
            spaghetti2dThickness, spaghetti3dRarity, spaghetti3dThickness, spaghettiRoughness,
            spaghettiRoughnessModulator, caveEntrance, caveLayer, caveCheese;
        Stretched spaghetti2d, spaghetti3d1, spaghetti3d2;
        std::optional<float> elevation; // of the flat tunnels, the same at every height
    };

    inline constexpr int kSurfaceNotFound = 0x7fff;
    inline constexpr int kCellHeight = 8;
    inline constexpr int kCellWidth = 4;

    class BedrockTerrain {
    public:
        explicit BedrockTerrain(const PositionalFactory& factory);

        DimensionDefinition Definition() const {
            return definition;
        }
        int MinY() const {
            return definition.minY;
        }
        int CellsY() const {
            return definition.height / kCellHeight;
        }
        int NoiseLevels() const {
            return CellsY() - 8 + 1;
        }
        int CornerLevels() const {
            return CellsY() + 1;
        }
        int SeaLevel() const {
            return kSeaLevel;
        }

        std::pair<float, float> ErosionAndOffset(int quartX, int quartZ) const;
        ClimateColumn Column(int x, int z) const;
        int PreliminarySurface(int quartX, int quartZ) const;
        // Densities at the 4x4 columns of cell corners of the chunk, noise levels per column, bottom up.
        void DensityCorners(int chunkX, int chunkZ, TerrainBuffers& buffers, std::vector<float>& out) const;

    private:
        struct Shape {
            float offset, factor, jaggedness;
        };
        std::pair<float, float> Shifted(float quartX, float quartZ) const;
        SplineInput Input(float x, float z) const;
        float OffsetOf(const SplineInput& in) const {
            return offsetSpline.Sample(in) + kGlobalOffset;
        }
        float FactorOf(const SplineInput& in) const {
            return factorSpline.Sample(in) * 128.0f;
        }
        Shape ColumnShape(int quartX, int quartZ) const;

        NormalNoise temperature, vegetation, continentalness, erosion, ridge, offset, jagged;
        CaveNoises caves;
        LegacyBlendedNoise blended;
        Spline offsetSpline, factorSpline, jaggednessSpline;
        DimensionDefinition definition;
    };
}
