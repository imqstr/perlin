#pragma once
#include "Walker.hpp"
#include "world/movement/PlayerPhysics.hpp"
#include "world/movement/Scaffolding.hpp"
#include "world/movement/PowderSnow.hpp"
#include "world/movement/FallDistance.hpp"
#include "world/movement/StatusEffect.hpp"

#include <cmath>
#include <bit>
#include <cstdio>
#include <functional>

using namespace perlin::physics;
using walk::Controls;
using walk::Step;
using walk::Traits;
using walk::Walker;

extern int failures;
#define CHECK(c)                                                                                             \
    do {                                                                                                     \
        if (!(c)) {                                                                                          \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c);                                         \
            failures++;                                                                                      \
        }                                                                                                    \
    } while (0)

struct TestWorld : World {
    std::function<BlockShape(int, int, int)> fn;
    std::function<bool(int, int)> ready;
    bds::TerrainHeightLimits limits;
    BlockShape Query(int x, int y, int z) const override;
    bool CollisionChunkReady(int x, int z) const override;
    bds::TerrainHeightLimits CollisionHeightLimits() const override;
};

bool Near(double a, double b, double eps);
BlockShape Full();
BlockShape Slab(double h);
void CheckFluidAndFlight();
void CheckWorldMovement();
