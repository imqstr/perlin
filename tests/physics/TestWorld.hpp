#pragma once
#include "Walker.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/Scaffolding.hpp"
#include "world/movement/PowderSnow.hpp"
#include "world/movement/FallDistance.hpp"
#include "world/movement/StatusEffect.hpp"

#include <cmath>
#include <bit>
#include <functional>

using namespace perlin::physics;
using walk::Controls;
using walk::Step;
using walk::Traits;
using walk::Walker;

struct TestWorld : World {
    std::function<BlockShape(int, int, int)> fn;
    std::function<bool(int, int)> ready;
    bds::TerrainHeightLimits limits;
    BlockShape Query(int x, int y, int z) const override;
    bool CollisionChunkReady(int x, int z) const override;
    bds::TerrainHeightLimits CollisionHeightLimits() const override;
};

BlockShape Full();
BlockShape Slab(double h);
