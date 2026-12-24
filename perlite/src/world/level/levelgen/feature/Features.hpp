#pragma once
#include "world/level/levelgen/feature/RegionView.hpp"

#include <array>
#include <cstdint>
#include <string_view>
#include <variant>
#include <vector>

namespace perlin::server::bedrock {
    // Each feature places itself at a position picked by its rule, drawing its shape from `random`.

    struct Ore {
        Ore(std::string_view name, int size, float discardWhenExposed = 0.0f);
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        int size;
        float discard;
        BlockId stoneOre, deepslateOre;
        BlockKinds stone, deepslate;
    };
    // Only fractional chances use a random word.
    bool OreRequiresExposureCheck(MersenneTwister& random, double discardChance);

    struct Tree {
        Tree(std::string_view wood, int minHeight, int maxHeight, bool conifer = false);
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        int minHeight, maxHeight;
        bool conifer;
        BlockId log, leaves, grass, dirt;
        BlockKinds soil, replaceable;
    };

    struct Flower {
        explicit Flower(std::string_view block);
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId block;
    };

    // A disk of sediment on the floor of shallow or deep water.
    struct SedimentDisk {
        SedimentDisk(std::string_view block, int maxRadius, int depth);
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId block;
        int maxRadius, depth;
        bool keepsGrass;
    };

    // Plants of one block, tried around the position.
    struct PlantPatch {
        enum class Soil : uint8_t { Any, Dry, Fertile };
        PlantPatch(BlockId block, int attempts, Soil soil);
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId block;
        int attempts;
        Soil soil;
    };

    // Plants that stand on top of themselves.
    struct StackedPlant {
        StackedPlant(std::string_view block, int attempts, int minHeight, int heightRange, bool needsSoil);
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId block;
        int attempts, minHeight, heightRange;
        bool needsSoil;
    };

    struct Kelp {
        Kelp();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        std::array<BlockId, 26> byAge;
    };
    struct Seagrass {
        Seagrass();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId single, lower, upper;
    };
    struct SeaPickles {
        SeaPickles();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        std::array<BlockId, 4> clusters;
    };

    struct HugeMushroom {
        HugeMushroom();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId brownCap, redCap, stem;
    };
    struct LeafLitter {
        LeafLitter();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        std::array<std::array<BlockId, 4>, 4> blocks; // by growth, then direction
    };
    struct MossVegetation {
        MossVegetation();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId moss, carpet, shortGrass, tallGrassLower, tallGrassUpper, azalea, floweringAzalea;
    };
    struct PointedDripstone {
        PointedDripstone();
        void Place(RegionView& view, const IVec3& p, MersenneTwister& random) const;
        BlockId rock;
        std::array<std::array<BlockId, 3>, 2> spikes; // standing or hanging, then tip, frustum and base
        BlockKinds host;
    };

    using Feature = std::variant<Ore, Tree, Flower, SedimentDisk, PlantPatch, StackedPlant, Kelp, Seagrass,
                                 SeaPickles, HugeMushroom, LeafLitter, MossVegetation, PointedDripstone>;
}
