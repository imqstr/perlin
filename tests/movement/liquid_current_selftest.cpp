#include "physics/Walker.hpp"

#include <gtest/gtest.h>

#include <array>
#include <map>

using namespace perlin;
using walk::Controls;
using walk::Traits;
using walk::Walker;

namespace {
    using Cell = std::array<int, 3>;

    physics::BlockShape water(int depth) {
        physics::BlockShape shape;
        shape.isAir = false;
        shape.fluid = 1;
        shape.fluidDepth = static_cast<uint8_t>(depth);
        return shape;
    }

    physics::BlockShape solid(std::optional<physics::LiquidWall> wall = std::nullopt) {
        physics::BlockShape shape;
        shape.isAir = false;
        shape.boxes.push_back({0, 0, 0, 1, 1, 1});
        shape.liquidWall = wall;
        return shape;
    }

    // Air above a floor whose top is at y = 40, with the blocks that a test puts in.
    struct Pool final : physics::World {
        std::map<Cell, physics::BlockShape> blocks;

        physics::BlockShape Query(int x, int y, int z) const override {
            const auto found = blocks.find({x, y, z});
            return found != blocks.end() ? found->second : y < 40 ? solid() : physics::BlockShape{};
        }
        void pour(std::initializer_list<std::array<int, 4>> cells) {
            for (const auto& [x, y, z, depth] : cells) {
                blocks[{x, y, z}] = water(depth);
            }
        }
    };

    Walker standing(double x, double y, double z) {
        Walker walker;
        walker.x = x;
        walker.y = y;
        walker.z = z;
        return walker;
    }

    // The push of the current alone, without gravity, drag or keys.
    physics::bds::Float3 push(const Pool& pool, Walker walker, const Controls& controls = {}) {
        walk::Step(walker, controls, Traits{}, pool);
        return {static_cast<float>(walker.vx) / 0.8f, static_cast<float>(walker.vy),
                static_cast<float>(walker.vz) / 0.8f};
    }

    // Water that falls back after its source was taken, two steps apart.
    Pool drainedPool(int ring) {
        Pool pool;
        pool.blocks[{-6001, 40, 1995}] = solid();
        pool.pour({{-6001, 40, 1996, 3},
                   {-6002, 40, 1996, ring},
                   {-6000, 40, 1996, ring},
                   {-6001, 40, 1997, ring},
                   {-6003, 40, 1996, 3},
                   {-6002, 40, 1995, 3},
                   {-6002, 40, 1997, 3}});
        return pool;
    }
}

TEST(LiquidCurrent, MatchesTheServerWhileThePoolDrains) {
    Walker walker = standing(-6000.76953125, 40, 1996.5548095703125);
    walker.vx = -0.011590887792408466;
    walker.vy = -0.004999999888241291;
    walker.vz = -0.0210890993475914;
    walker.yaw = -116.87147521972656f;
    walker.onGround = true;
    walker.inWater = true;
    walk::Step(walker, Controls{.forward = -1}, Traits{}, drainedPool(4));
    EXPECT_EQ(walker.vx, -0.023259624838829041);
    EXPECT_EQ(walker.vz, 0.0014159352285787463);
}

TEST(LiquidCurrent, RunsOverAnEdgeUnlessTheBlockStopsIt) {
    const auto pushWith = [](std::optional<physics::BlockShape> beside) {
        Pool pool;
        pool.pour({{0, 41, 0, 1}, {1, 40, 0, 8}});
        pool.blocks[{0, 40, 0}] = solid();
        if (beside) {
            pool.blocks[{1, 41, 0}] = *beside;
        }
        return push(pool, standing(0.5, 41, 0.5)).x;
    };
    EXPECT_GT(pushWith(std::nullopt), 0);
    EXPECT_EQ(pushWith(solid()), 0);
    EXPECT_GT(pushWith(solid(physics::kNoLiquidWall)), 0) << "a carpet has a box but holds no water";
    physics::BlockShape sign;
    sign.isAir = false;
    sign.liquidWall = physics::kFullLiquidWall;
    EXPECT_EQ(pushWith(sign), 0) << "a sign has no box but holds the water";
}

TEST(LiquidCurrent, FallingWaterPullsDownAlongAnyWall) {
    const auto pull = [](std::optional<physics::BlockShape> beside) {
        Pool pool;
        for (int y = 40; y < 45; ++y) {
            pool.pour({{0, y, 0, 8}});
            if (beside) {
                pool.blocks[{1, y, 0}] = *beside;
            }
        }
        return push(pool, standing(0.5, 41, 0.5)).y;
    };
    physics::BlockShape slab;
    slab.isAir = false;
    slab.boxes.push_back({0, 0, 0, 1, 0.5, 1});
    const float freely = pull(std::nullopt);
    EXPECT_LT(pull(solid()), freely);
    EXPECT_EQ(pull(slab), pull(solid()));
    EXPECT_LT(pull(solid(physics::LiquidWall{.guidesFall = true})), freely);
    EXPECT_EQ(pull(solid(physics::LiquidWall{.stopsFlow = true})), freely);
}
