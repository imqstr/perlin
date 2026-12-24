#include "client/systems/player/correction/Replay.hpp"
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

TEST(LiquidCurrent, StillPushesOnTheTickOfTheTakeOff) {
    Pool pool;
    pool.blocks[{-6001, 40, 2000}] = solid();
    pool.pour({{-6000, 40, 2000, 8}, {-5999, 40, 2000, 1}, {-5998, 40, 2000, 2}});
    Walker walker = standing(-5999.0908203125, 40.557693481445312, 2000.528076171875);
    walker.vx = 0.090049862861633301;
    walker.vz = -0.093803033232688904;
    walker.yaw = -146.14755249023438f;
    walker.inWater = true;
    walk::Step(walker, Controls{.forward = 1, .sprint = true, .flying = true, .flyToggled = true}, Traits{},
               pool);
    EXPECT_EQ(walker.vx, 0.10048539936542511);
    EXPECT_EQ(walker.vz, -0.099072299897670746);
}

TEST(LiquidCurrent, LeavesFlyersAloneUntilTheTickAfterTheyLand) {
    Pool pool;
    pool.pour({{0, 40, 0, 1}, {1, 40, 0, 2}, {-1, 40, 0, 0}, {0, 40, 1, 2}, {0, 40, -1, 2}});
    const Walker walker = standing(0.5, 40, 0.5);
    EXPECT_GT(push(pool, walker).x, 0);
    EXPECT_EQ(push(pool, walker, {.flying = true}).x, 0);
    EXPECT_EQ(push(pool, walker, {.flying = false, .flyToggled = true}).x, 0);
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

TEST(BubbleColumn, LiftsOnTheTickOfTheTakeOff) {
    Pool pool;
    for (int y = 40; y < 45; ++y) {
        auto column = water(0);
        column.bubbleColumn = 1;
        pool.blocks[{0, y, 0}] = column;
    }
    const auto lift = [&](const Controls& controls) {
        Walker walker = standing(0.5, 41, 0.5);
        walk::Step(walker, controls, Traits{}, pool);
        return walker.vy;
    };
    EXPECT_GT(lift({}), 0.05);
    EXPECT_GT(lift({.flying = true, .flyToggled = true}), 0.05);
    EXPECT_LT(lift({.flying = false, .flyToggled = true}), 0.05);
    EXPECT_EQ(lift({.flying = true}), 0);
}

TEST(MovementReplay, KeepsTheBlocksOfItsFirstRun) {
    Pool pool;
    Walker walker = standing(0.5, 40, 0.65);
    walker.onGround = true;
    walker.vy = -0.0784f;
    movement::PredictedTicks history;
    movement::PredictedTick tick{.tick = 1, .orders = walk::ordersOf({}, {}), .before = walk::bodyOf(walker)};
    tick.orders.edit<physics::MoveVector>().forward = 1;
    history.record(std::move(tick));
    const auto run = [&](movement::Body from) {
        return movement::replay(history, 0, std::move(from), pool).get<physics::State>();
    };
    const auto first = run(walk::bodyOf(walker));
    ASSERT_GT(first.z, 0.7);

    pool.blocks[{0, 40, 1}] = solid();
    EXPECT_EQ(run(walk::bodyOf(walker)).z, first.z) << "a block that came later is not in the way";

    walker.x = 2;
    const auto moved = run(walk::bodyOf(walker));
    EXPECT_EQ(moved.y, 40) << "the world fills in the floor that the first run did not touch";
    EXPECT_TRUE(moved.onGround);

    walker.x = 0.5;
    walker.z = -2.5;
    pool.blocks[{0, 40, -2}] = solid();
    walker.vz = 0.5;
    EXPECT_EQ(run(walk::bodyOf(walker)).z, -2.3f) << "two blocks away it meets the blocks of now";
}
