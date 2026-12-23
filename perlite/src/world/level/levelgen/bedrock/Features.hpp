#pragma once
#include "world/level/chunk/Chunk.hpp"
#include "world/level/levelgen/bedrock/Pack.hpp"
#include <memory>

namespace perlin::server::bedrock {
    class MersenneTwister;
    // Decide whether this eligible ore cell must be tested for air exposure.
    // Only fractional discard chances consume a random word.
    bool OreRequiresExposureCheck(MersenneTwister& random, double discardChance);
    // World-independent simplex field used by the vanilla query.noise feature expressions.
    float FeatureMolangNoise(float x, float z);
    // An immutable, data-driven subset of BDS's feature and rule language. Unknown
    // expressions and feature types are not interpreted as successful placements.
    // Decoration replays adjacent origin chunks and clips writes to the destination.
    class FeatureDecorator {
    public:
        FeatureDecorator(int64_t seed, const Pack& pack);
        ~FeatureDecorator();
        FeatureDecorator(const FeatureDecorator&) = delete;
        FeatureDecorator& operator=(const FeatureDecorator&) = delete;
        size_t RuleCount() const;
        size_t UnsupportedRuleCount() const;
        size_t NativeTemplateCount() const;
        void Decorate(ChunkPos pos, const ChunkColumn* const region[], ChunkColumn& out) const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
    };
}
