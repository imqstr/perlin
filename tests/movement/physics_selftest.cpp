#include "physics/TestWorld.hpp"

#include <gtest/gtest.h>

TEST(PlayerPhysics, ImmobilePlayerHoldsStill) {
    TestWorld cage;
    cage.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker state;
    state.x = 0.5;
    state.y = 70;
    state.z = 0.5;
    state.vx = 0.2;
    state.vy = -0.3;
    state.vz = 0.1;
    state.onGround = true;
    state.verticalCollision = true;

    Controls controls;
    controls.forward = 1;
    controls.jump = true;
    controls.immobile = true;
    EXPECT_FALSE(Step(state, controls, Traits{}, cage));
    EXPECT_EQ(state.x, 0.5);
    EXPECT_EQ(state.y, 70);
    EXPECT_EQ(state.z, 0.5);
    EXPECT_EQ(state.vx, 0);
    EXPECT_EQ(state.vy, 0);
    EXPECT_EQ(state.vz, 0);
    EXPECT_TRUE(state.onGround);
    EXPECT_TRUE(state.verticalCollision);

    state.onGround = false;
    EXPECT_FALSE(Step(state, controls, Traits{}, cage));
    EXPECT_EQ(state.y, 70);
    EXPECT_EQ(state.vy, 0);
    EXPECT_FALSE(state.onGround);

    controls = {};
    Step(state, controls, Traits{}, cage);
    EXPECT_LT(state.vy, 0);
    Step(state, controls, Traits{}, cage);
    EXPECT_LT(state.y, 70);
}

TEST(PlayerPhysics, EffectReplayStartsAfterTheCorrection) {
    EXPECT_FALSE(bds::ReplaysStatusEffectAt(0, 119));
    EXPECT_FALSE(bds::ReplaysStatusEffectAt(118, 118));
    {
        // Start at the server correction for tick 118. The effect arrived after tick 119 was sent,
        // so the first retained tick must be simulated again with Slow Falling.
        TestWorld empty;
        empty.fn = [](int, int, int) {
            return BlockShape{};
        };
        Walker state;
        state.x = state.z = 0.5;
        state.y = 120.92160034179688;
        state.vy = -0.155232f;
        for (uint64_t tick = 119; tick <= 131; ++tick) {
            Traits attributes;
            attributes.slowFalling = bds::ReplaysStatusEffectAt(118, tick);
            Step(state, Controls{}, attributes, empty);
        }
        EXPECT_NEAR(state.y, 118.41779327392578, 0.00002);
        EXPECT_NEAR(state.vy, -0.23255602, 0.000001);
    }
}

TEST(PlayerPhysics, EffectTicksCountDown) {
    EXPECT_EQ(bds::StatusEffectTicksAt(40, 100, 100), 40);
    EXPECT_EQ(bds::StatusEffectTicksAt(40, 100, 139), 1);
    EXPECT_EQ(bds::StatusEffectTicksAt(40, 100, 140), 0);
    EXPECT_EQ(bds::StatusEffectTicksAt(40, 100, 150), 0);
    EXPECT_EQ(bds::StatusEffectTicksAt(32767 * 20, 100, 100 + 32767 * 20), 0);
    EXPECT_EQ(bds::StatusEffectTicksAt(INT32_MAX, 0, UINT64_MAX), 0);
    EXPECT_EQ(bds::StatusEffectTicksAt(-1, 100, UINT64_MAX), -1);
}

TEST(PlayerPhysics, FarCoordinatesStayFinite) {
    Traits attr;
    TestWorld air;
    int queries = 0;
    air.fn = [&](int, int, int) {
        ++queries;
        return BlockShape{};
    };
    const float edge = std::nextafter(33554432.0f, 0.0f);
    const std::array<std::array<float, 3>, 6> positions{{{200000, 20000, -200000},
                                                         {-200000, -20000, 200000},
                                                         {edge, 64, -edge},
                                                         {-edge, 64, edge},
                                                         {0, edge, 0},
                                                         {0, -edge, 0}}};
    for (const auto& position : positions) {
        Walker state;
        state.x = position[0];
        state.y = position[1];
        state.z = position[2];
        state.vx = 0.25;
        state.vz = -0.25;
        queries = 0;
        for (int tick = 0; tick < 4; ++tick)
            Step(state, Controls{}, attr, air);
        EXPECT_TRUE(std::isfinite(state.x));
        EXPECT_TRUE(std::isfinite(state.y));
        EXPECT_TRUE(std::isfinite(state.z));
        EXPECT_TRUE(std::isfinite(state.vx));
        EXPECT_TRUE(std::isfinite(state.vy));
        EXPECT_TRUE(std::isfinite(state.vz));
        EXPECT_LT(queries, 20000);
    }
}

TEST(PlayerPhysics, PoseFitsUnderBlocks) {
    TestWorld world;
    world.fn = [](int x, int y, int z) {
        return x == 1 && y == 1 && z == 0 ? Full() : BlockShape{};
    };
    Walker state;
    state.x = .705;
    state.y = 1;
    state.z = .5;
    EXPECT_TRUE(PoseFits(state, world, kStandHeight));
    state.x = .72;
    EXPECT_FALSE(PoseFits(state, world, kStandHeight));
    world.fn = [](int, int y, int) {
        return y == 0 ? Slab(.25) : BlockShape{};
    };
    state.x = .5;
    state.y = .245;
    EXPECT_TRUE(PoseFits(state, world, kStandHeight));
    world.fn = [](int, int y, int) {
        return y == 2 ? Full() : BlockShape{};
    };
    state.y = .5;
    EXPECT_FALSE(PoseFits(state, world, kStandHeight));
    EXPECT_TRUE(PoseFits(state, world, kSneakHeight));
}

TEST(PlayerPhysics, TeleportSkipsOneTick) {
    Traits attr;
    TestWorld air;
    air.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker s;
    s.y = 20;
    s.hasTeleported = true;
    Controls in;
    in.forward = 1;
    in.movementEffects.push_back({100, 2, 1});
    Step(s, in, attr, air);
    EXPECT_EQ(s.x, 0);
    EXPECT_EQ(s.y, 20);
    EXPECT_EQ(s.z, 0);
    EXPECT_EQ(s.vx, 0);
    EXPECT_EQ(s.vy, 0);
    EXPECT_EQ(s.vz, 0);
    EXPECT_FALSE(s.hasTeleported);
    EXPECT_EQ(s.movementEffects[1].remaining, 1);
    in.movementEffects.clear();
    Step(s, in, attr, air);
    EXPECT_LT(s.vy, 0);
    EXPECT_GT(s.vx * s.vx + s.vz * s.vz, 0);
    EXPECT_EQ(s.movementEffects[1].type, -1);
}

TEST(PlayerPhysics, TeleportStillJumps) {
    Traits attr;
    TestWorld ground;
    ground.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    s.onGround = true;
    s.hasTeleported = true;
    Controls in;
    in.jump = true;
    EXPECT_TRUE(Step(s, in, attr, ground));
    EXPECT_EQ(s.y, 0);
    EXPECT_EQ(s.jumpDelay, 10);
    EXPECT_NEAR(s.vy, 0.42f, 1e-7);
    EXPECT_FALSE(s.hasTeleported);
    EXPECT_FALSE(Step(s, in, attr, ground));
    EXPECT_GT(s.y, 0);
    EXPECT_GT(s.vy, 0);
    EXPECT_LT(s.vy, 0.42f);
}

TEST(PlayerPhysics, CreativeFlightMatchesTheServer) {
    Traits attr;
    TestWorld air;
    air.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker s;
    s.x = s.z = 0.5;
    s.y = -58.83389663696289f;
    s.vy = 0.0830778256058693f;
    Controls start;
    start.flying = start.flyToggled = start.creativeFlight = true;
    start.jump = start.flyUp = true;
    Step(s, start, attr, air);
    EXPECT_EQ(s.y, -0x1.d4ce7ap+5f);
    EXPECT_EQ(s.vy, 0x1.333bbcp-3f);
    Controls hover;
    hover.flying = hover.creativeFlight = true;
    Step(s, hover, attr, air);
    EXPECT_EQ(s.y, -0x1.d45b44p+5f);
    EXPECT_EQ(s.vy, 0x1.14829p-5f);

    Controls stop;
    stop.flyToggled = stop.creativeFlight = true;
    Step(s, stop, attr, air);
    EXPECT_EQ(s.y, -0x1.d41624p+5f);
    EXPECT_EQ(s.vy, 0x1.4bcfep-6f);
}

TEST(PlayerPhysics, TeleportInWaterKeepsSwimming) {
    Traits attr;
    TestWorld water;
    water.fn = [](int, int, int) {
        BlockShape shape;
        shape.fluid = 1;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    Walker s;
    s.hasTeleported = true;
    Controls in;
    in.swimming = true;
    in.headInWater = true;
    in.lookY = -1;
    Step(s, in, attr, water);
    EXPECT_TRUE(s.inWater);
    EXPECT_TRUE(s.swimming);
    EXPECT_NEAR(s.vy, -0.085f, 1e-7);
    EXPECT_EQ(s.y, 0);
    EXPECT_FALSE(s.hasTeleported);
    Step(s, in, attr, water);
    EXPECT_NEAR(s.y, -0.162775f, 1e-6);
    EXPECT_NEAR(s.vy, -0.13022f, 1e-6);
}

TEST(PlayerPhysics, Scaffolding) {
    Traits attr;
    TestWorld scaffold;
    scaffold.fn = [](int, int y, int) {
        if (y < 0)
            return Full();
        BlockShape shape;
        if (y < 4)
            shape.scaffoldingStability = 0;
        return shape;
    };
    Walker s;
    s.x = s.z = 0.5;
    s.y = 4;
    s.vy = -0.1;
    Step(s, Controls{}, attr, scaffold);
    EXPECT_EQ(s.y, 4);
    EXPECT_TRUE(s.onGround);
    Controls down;
    down.sneak = true;
    down.overDescendableBlock = true;
    down.gravity.overScaffolding = true;
    s.fallDistance = 20;
    Step(s, down, attr, scaffold);
    EXPECT_NEAR(s.y, 3.85, 1e-6);
    EXPECT_NEAR(s.vy, -0.147, 1e-7);
    EXPECT_EQ(s.fallDistance, 0);
    s = Walker{};
    s.x = s.z = 0.5;
    s.onGround = true;
    Controls up;
    up.jump = true;
    up.gravity.inScaffolding = true;
    for (int i = 0; i < 10; ++i)
        Step(s, up, attr, scaffold);
    EXPECT_NEAR(s.y, 1.5, 1e-6);
    EXPECT_NEAR(s.vy, 0.0686, 1e-7);
    EXPECT_EQ(s.jumpDelay, 9);
    s = Walker{};
    s.x = s.z = 0.5;
    s.onGround = true;
    up.gravity.inScaffolding = false;
    up.inAscendableBlock = true;
    Step(s, up, attr, scaffold);
    EXPECT_NEAR(s.y, 0.15, 1e-7);
    EXPECT_NEAR(s.vy, 0.0686, 1e-7);
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 2;
    up.gravity.descendThroughBlock = true;
    Step(s, up, attr, scaffold);
    EXPECT_LT(s.vy, 0);
    EXPECT_EQ(s.y, 2);
    const bds::CollisionBox body{0.2f, 4, 0.2f, 0.8f, 5.8f, 0.8f};
    EXPECT_TRUE(bds::ScaffoldingSupports(body, {0, 3, 0}, 0, false));
    EXPECT_FALSE(bds::ScaffoldingSupports(body, {0, 3, 0}, 7, false));
    EXPECT_FALSE(bds::ScaffoldingSupports(body, {0, 3, 0}, 0, true));
    EXPECT_FALSE(bds::ScaffoldingSupports(body, {1, 3, 0}, 0, false));
    EXPECT_FALSE(bds::ScaffoldingSupports(body, {0, 4, 0}, 0, false));
    const auto readScaffold = [](int32_t x, int32_t y, int32_t z) {
        using Cell = bds::ScaffoldingCell;
        if (x == 1 && z == 0 && y >= 1 && y <= 3)
            return Cell::Scaffold;
        return y <= 0 ? Cell::Other : Cell::Air;
    };
    auto contact = bds::SenseScaffolding({0.4f, 1.9f, 0.2f, 1, 3.7f, 0.8f}, readScaffold);
    EXPECT_TRUE(contact.inside);
    EXPECT_TRUE(contact.ascendable);
    EXPECT_FALSE(contact.over);
    EXPECT_FALSE(contact.descendable);
    contact = bds::SenseScaffolding({0.4f, 2, 0.2f, 1, 3.8f, 0.8f}, readScaffold);
    EXPECT_TRUE(contact.inside);
    EXPECT_TRUE(contact.over);
    EXPECT_TRUE(contact.ascendable);
    EXPECT_TRUE(contact.descendable);
    contact = bds::SenseScaffolding({0.4f, 4, 0.2f, 1, 5.8f, 0.8f}, readScaffold);
    EXPECT_FALSE(contact.inside);
    EXPECT_TRUE(contact.over);
    EXPECT_FALSE(contact.ascendable);
    EXPECT_TRUE(contact.descendable);
    contact = bds::SenseScaffolding({0.4f, 2, 0.2f, 1, 3.8f, 0.8f}, [](int32_t, int32_t y, int32_t) {
        return y == 2 ? bds::ScaffoldingCell::Scaffold : bds::ScaffoldingCell::Water;
    });
    EXPECT_TRUE(contact.inside);
    EXPECT_FALSE(contact.ascendable);
    EXPECT_FALSE(contact.descendable);
}

TEST(PlayerPhysics, BerriesAndWebsSlowDown) {
    Traits attr;
    TestWorld berries;
    berries.fn = [](int, int y, int) {
        if (y < 0)
            return Full();
        BlockShape shape;
        shape.berryBush = y == 0;
        return shape;
    };
    Walker s;
    s.onGround = true;
    Step(s, Controls{}, attr, berries);
    EXPECT_EQ(s.stuckX, 0.8f);
    EXPECT_EQ(s.stuckY, 0.75f);
    EXPECT_EQ(s.stuckZ, 0.8f);
    Controls jump;
    jump.jump = true;
    Step(s, jump, attr, berries);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(s.y)), 0x3ea147ae);
    berries.fn = [](int x, int y, int) {
        if (y < 0)
            return Full();
        BlockShape shape;
        shape.web = y == 0 && x < 0;
        shape.berryBush = y == 0 && x >= 0;
        return shape;
    };
    s = Walker{};
    s.onGround = true;
    Step(s, Controls{}, attr, berries);
    EXPECT_EQ(s.stuckX, 0.25f);
    EXPECT_EQ(s.stuckY, 0.05f);
    EXPECT_EQ(s.stuckZ, 0.25f);
    Traits woven = attr;
    woven.weaving = true;
    s = Walker{};
    s.onGround = true;
    Step(s, Controls{}, woven, berries);
    EXPECT_EQ(s.stuckX, 0.25f);
    EXPECT_EQ(s.stuckY, 0.05f);
    EXPECT_EQ(s.stuckZ, 0.25f);
    berries.fn = [](int, int y, int) {
        if (y < 0)
            return Full();
        BlockShape shape;
        shape.web = y == 0;
        return shape;
    };
    s = Walker{};
    s.onGround = true;
    Step(s, Controls{}, woven, berries);
    EXPECT_EQ(s.stuckX, 0.5f);
    EXPECT_EQ(s.stuckY, 0.25f);
    EXPECT_EQ(s.stuckZ, 0.5f);
    woven.weaving = false;
    s.vz = 1;
    Step(s, Controls{}, woven, berries);
    EXPECT_EQ(s.z, 0.5);
    EXPECT_EQ(s.stuckX, 0.25f);
    EXPECT_EQ(s.stuckY, 0.05f);
    s.vz = 1;
    Step(s, Controls{}, woven, berries);
    EXPECT_EQ(s.z, 0.75);
    woven.weaving = true;
    Controls flight;
    flight.flying = flight.creativeFlight = true;
    Step(s, flight, woven, berries);
    EXPECT_EQ(s.stuckX, 0);
    EXPECT_EQ(s.stuckY, 0);
    EXPECT_EQ(s.stuckZ, 0);
}

TEST(PlayerPhysics, PowderSnow) {
    Traits attr;
    TestWorld powder;
    powder.fn = [](int, int y, int) {
        if (y < 0)
            return Full();
        BlockShape shape;
        shape.powderSnow = y < 4;
        return shape;
    };
    Walker s;
    s.x = s.z = 0.5;
    s.onGround = true;
    Controls jump;
    Step(s, jump, attr, powder);
    EXPECT_EQ(s.stuckX, 0.9f);
    EXPECT_EQ(s.stuckY, 1.5f);
    EXPECT_EQ(s.stuckZ, 0.9f);
    jump.jump = true;
    Step(s, jump, attr, powder);
    EXPECT_NEAR(s.y, 0.63, 1e-7);
    EXPECT_NEAR(s.vy, -0.0784, 1e-7);
    s = Walker{};
    s.x = s.z = 0.5;
    jump.flying = true;
    jump.creativeFlight = true;
    Step(s, jump, attr, powder);
    EXPECT_EQ(s.stuckX, 0);
    EXPECT_EQ(s.stuckY, 0);
    EXPECT_EQ(s.stuckZ, 0);
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 4;
    s.vy = -0.1;
    Controls boots;
    boots.canStandOnPowderSnow = true;
    Step(s, boots, attr, powder);
    EXPECT_EQ(s.y, 4);
    EXPECT_TRUE(s.onGround);
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 4;
    s.vy = -0.3;
    s.fallDistance = 3;
    Step(s, Controls{}, attr, powder);
    EXPECT_NEAR(s.y, 3.9, 1e-6);
    EXPECT_TRUE(s.onGround);
    EXPECT_EQ(bds::PowderSnowSupportHeight(4, 4, true, 3, true), 0);
    EXPECT_EQ(bds::PowderSnowSupportHeight(3.9f, 4, false, 3, true), 0);
    EXPECT_EQ(bds::PowderSnowSupportHeight(4, 4, false, 2.5f, false), 0);
    EXPECT_EQ(bds::PowderSnowSupportHeight(4, 4, false, std::numeric_limits<float>::quiet_NaN(), false),
              0.9f);
    {

        float freeze = 0;
        for (int i = 0; i < 42; ++i)
            freeze = bds::FreezeStep(freeze, true);
        const float amount = freeze * -0.05f;
        const float speed = 0.1f + amount;
        const float accel = speed * 0.98f;
        const float step = accel * 0.9f;
        EXPECT_EQ(1.5f + step, 1.57497001f);

        freeze = 1.0f;
        for (int i = 0; i < 50; ++i)
            freeze = bds::FreezeStep(freeze, false);
        const float thawAmount = freeze * -0.05f;
        const float thawBase = 0.1f + thawAmount;
        EXPECT_EQ((0.3f + 1.0f) * thawBase, 0.111428626f);
        const auto snowAt = [](int x, int y, int z) {
            return x == 0 && y == -61 && z == 1;
        };
        EXPECT_TRUE(bds::TouchesPowderSnow(-0.3f, -60.1451f, 1.2f, 0.3f, -58.3451f, 1.8f, snowAt));
        EXPECT_FALSE(bds::TouchesPowderSnow(-0.3f, -60.0f, 1.2f, 0.3f, -58.2f, 1.8f, snowAt));
    }
    const auto snowCells = [](int32_t, int32_t, int32_t) {
        return bds::ScaffoldingCell::PowderSnow;
    };
    auto snowContacts = bds::SenseScaffolding({0, 1, 0, 1, 2.8f, 1}, snowCells, true);
    EXPECT_TRUE(snowContacts.ascendable);
    EXPECT_TRUE(snowContacts.descendable);
    EXPECT_FALSE(snowContacts.inside);
    EXPECT_FALSE(snowContacts.over);
    snowContacts = bds::SenseScaffolding({0, 1, 0, 1, 2.8f, 1}, snowCells, false);
    EXPECT_FALSE(snowContacts.ascendable);
    EXPECT_FALSE(snowContacts.descendable);
    for (bool powderFirst : {false, true}) {
        const auto mixed = bds::SenseScaffolding(
            {0, 1, 0, 1, 2.8f, 1},
            [&](int32_t, int32_t y, int32_t z) {
                using Cell = bds::ScaffoldingCell;
                if (y != 0)
                    return Cell::Other;
                return (z == 0) == powderFirst ? Cell::PowderSnow : Cell::Scaffold;
            },
            true);
        EXPECT_TRUE(mixed.over);
        EXPECT_TRUE(mixed.descendable);
        EXPECT_EQ(mixed.overPowderSnow, powderFirst);
    }
}

TEST(PlayerPhysics, FallDistance) {
    Traits attr;
    EXPECT_EQ(bds::FallDistanceAfterMove(3, -0.25f, false, false), 3.25f);
    EXPECT_EQ(bds::FallDistanceAfterMove(3, -0.25f, true, false), 0);
    EXPECT_EQ(bds::FallDistanceAfterMove(3, 0.25f, false, false), 0);
    EXPECT_EQ(bds::FallDistanceAfterMove(3, 0, false, false), 0);
    EXPECT_EQ(bds::FallDistanceAfterMove(3, -0.25f, false, true), 0.25f);
    EXPECT_EQ(bds::FallDistanceAfterMove(3, -0.25f, false, false, true), 0);
    EXPECT_EQ(bds::FallDistanceAfterMove(3, -0.25f, false, true, false, true), 3.25f);
    float distance = 7;
    bds::ResetClimbingFallDistance(distance, true, false, false, false, false);
    EXPECT_EQ(distance, 0);
    distance = 7;
    bds::ResetClimbingFallDistance(distance, false, false, true, false, false);
    EXPECT_EQ(distance, 7);
    bds::ResetClimbingFallDistance(distance, false, true, false, true, false);
    EXPECT_EQ(distance, 7);
    bds::ResetClimbingFallDistance(distance, false, true, false, true, true);
    EXPECT_EQ(distance, 0);
    float negativeZero = -0.0f;
    bds::ResetClimbingFallDistance(negativeZero, true, true, true, false, false);
    EXPECT_EQ(std::bit_cast<uint32_t>(negativeZero), 0x80000000);
    TestWorld ladder;
    ladder.fn = [](int, int, int) {
        BlockShape shape;
        shape.climbable = true;
        return shape;
    };
    Walker falling;
    falling.y = 30;
    falling.vy = -0.2;
    falling.fallDistance = 7;
    Step(falling, Controls{}, attr, ladder);
    EXPECT_EQ(falling.fallDistance, 0.2f);
    Step(falling, Controls{}, attr, ladder);
    EXPECT_EQ(falling.fallDistance, 0.2f);
}

TEST(PlayerPhysics, LavaCutsTheFall) {
    Traits attr;
    TestWorld lava;
    uint8_t fluid = 2;
    lava.fn = [&](int, int, int) {
        BlockShape shape;
        shape.fluid = fluid;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    Walker s;
    s.fallDistance = 12;
    s.y = 10;
    s.vy = -0.2;
    Step(s, Controls{}, attr, lava);
    EXPECT_TRUE(s.inLava);
    EXPECT_FALSE(s.inWater);
    EXPECT_EQ(std::bit_cast<uint32_t>(s.fallDistance), 0x40c66666);
    Step(s, Controls{}, attr, lava);
    EXPECT_EQ(std::bit_cast<uint32_t>(s.fallDistance), 0x404e147a);
    fluid = 0;
    Step(s, Controls{}, attr, lava);
    EXPECT_FALSE(s.inLava);
    EXPECT_EQ(std::bit_cast<uint32_t>(s.fallDistance), 0x40533332);
}

TEST(PlayerPhysics, ClimbsOutOfWaterAtALedge) {
    Traits attr;
    TestWorld ledge;
    ledge.fn = [](int, int y, int z) {
        if (z == 1 && y == 0)
            return Slab(0.6);
        BlockShape shape;
        if (y == 0) {
            shape.fluid = 1;
            shape.fluidLevel = 1;
            shape.fluidDepth = 0;
        }
        return shape;
    };
    Walker s;
    s.x = 0.5;
    s.z = 0.69;
    s.y = 0.1;
    s.vz = 0.1;
    Step(s, Controls{}, attr, ledge);
    EXPECT_TRUE(s.inWater);
    EXPECT_TRUE(s.horizontalCollision);
    EXPECT_NEAR(s.vy, -0.005, 1e-7);
    s = Walker{};
    s.x = 0.5;
    s.z = 0.69;
    s.y = 0.5;
    s.vz = 0.1;
    Step(s, Controls{}, attr, ledge);
    EXPECT_TRUE(s.inWater);
    EXPECT_TRUE(s.horizontalCollision);
    EXPECT_EQ(s.vy, static_cast<double>(0.3f));
}

TEST(PlayerPhysics, BubbleColumns) {
    Traits attr;
    TestWorld column;
    int8_t direction = 1;
    column.fn = [&](int, int, int) {
        BlockShape shape;
        shape.fluid = 1;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        shape.bubbleColumn = direction;
        return shape;
    };
    Walker s;
    s.x = s.z = 0.5;
    s.y = 10;
    s.fallDistance = 12;
    Step(s, Controls{}, attr, column);
    EXPECT_NEAR(s.vy, 0.115, 1e-7);
    EXPECT_EQ(s.fallDistance, 0);
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 10.5;
    Step(s, Controls{}, attr, column);
    EXPECT_NEAR(s.vy, 0.175, 1e-7);
    for (int i = 0; i < 80; ++i)
        Step(s, Controls{}, attr, column);
    EXPECT_EQ(s.vy, static_cast<double>(0.7f));
    direction = -1;
    for (int i = 0; i < 80; ++i)
        Step(s, Controls{}, attr, column);
    EXPECT_EQ(s.vy, static_cast<double>(-0.3f));
    direction = 0;
    Step(s, Controls{}, attr, column);
    EXPECT_NEAR(s.vy, -0.245, 1e-7);

    column.fn = [](int, int y, int) {
        if (y >= 12)
            return Full();
        BlockShape shape;
        shape.fluid = 1;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        shape.bubbleColumn = 1;
        return shape;
    };
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 10;
    Controls crouch;
    crouch.sneak = true;
    for (int i = 0; i < 20; ++i)
        Step(s, crouch, attr, column);
    EXPECT_NEAR(s.y, 10.51, 2e-6);
    EXPECT_NEAR(s.vy, 0.115, 1e-7);
    EXPECT_FALSE(PoseFits(s, column, kStandHeight));
    EXPECT_TRUE(PoseFits(s, column, kSneakHeight));

    column.fn = [](int, int y, int) {
        BlockShape shape;
        if (y < 11) {
            shape.fluid = 1;
            shape.fluidLevel = 1;
            shape.fluidDepth = 0;
            shape.bubbleColumn = 1;
        }
        return shape;
    };
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 10;
    Step(s, Controls{}, attr, column);
    EXPECT_NEAR(s.vy, 0.095, 1e-7);
    float fall = 10;
    EXPECT_EQ(bds::BubbleColumnVelocity(1.79f, false, fall, true), 1.8f);
    EXPECT_EQ(fall, 0);
    EXPECT_EQ(bds::BubbleColumnVelocity(-0.89f, true, fall, true), -0.9f);
    s = Walker{};
    s.x = s.z = 0.5;
    s.y = 10;
    Controls flying;
    flying.flying = true;
    Step(s, flying, attr, column);
    EXPECT_EQ(s.vy, 0);
}

TEST(PlayerPhysics, LeavingTheWaterStopsSwimming) {
    Traits attr;
    TestWorld surface;
    surface.fn = [](int, int y, int) {
        BlockShape b;
        if (y == 0) {
            b.fluid = 1;
            b.fluidLevel = 1;
            b.fluidDepth = 0;
        }
        return b;
    };
    Walker s;
    s.y = 0.64;
    s.swimming = true;
    s.collisionHeight = static_cast<float>(kCrawlHeight);
    Step(s, Controls{}, attr, surface);
    EXPECT_TRUE(s.inWater);
    EXPECT_FALSE(s.swimming);
    EXPECT_NE(FluidAround(surface, BoundingBox(s, false)), kWaterMaterial);
    Step(s, Controls{}, attr, surface);
    EXPECT_FALSE(s.inWater);
}

TEST(PlayerPhysics, FluidAroundAsksForEachBlockOnce) {
    TestWorld pool;
    int fluid = 0, asked = 0;
    pool.fn = [&](int x, int y, int) {
        ++asked;
        BlockShape b;
        b.fluid = static_cast<uint8_t>(y == 0 ? x == 0 ? fluid : 1 : 0);
        return b;
    };
    Walker s;
    s.x = s.z = 0.5;
    EXPECT_EQ(FluidAround(pool, BoundingBox(s, false)), 0u);
    EXPECT_EQ(asked, 2);
    fluid = 1;
    EXPECT_EQ(FluidAround(pool, BoundingBox(s, false)), kWaterMaterial);
    fluid = 2;
    EXPECT_EQ(FluidAround(pool, BoundingBox(s, false)), kLavaMaterial);
    s.x = 0.9;
    EXPECT_EQ(FluidAround(pool, BoundingBox(s, false)), kLavaMaterial) << "lava counts before water";
}

TEST(PlayerPhysics, SlowInputIsScaledOnce) {
    Traits attr;

    {
        const auto axial = ProcessMoveInput(1, 0, false, false, 0.35f);
        const auto diagonal = ProcessMoveInput(1, 1, false, false, 0.35f);
        EXPECT_NEAR(axial.forward, 0.1225, 1e-7);
        EXPECT_NEAR(std::hypot(diagonal.forward, diagonal.strafe), axial.forward, 1e-7);
        EXPECT_NEAR(ProcessMoveInput(1, 0, true, false, 0.35f).forward, 0.03675, 1e-7);
        EXPECT_NEAR(ProcessMoveInput(1, 0, true, true, 0.35f).forward, 0.1225, 1e-7);
        TestWorld ground;
        ground.fn = [](int, int y, int) {
            return y < 0 ? Full() : BlockShape{};
        };
        Walker s;
        Controls in;
        in.forward = axial.forward;
        for (int i = 0; i < 60; ++i)
            Step(s, in, attr, ground);
        const double z = s.z;
        for (int i = 0; i < 20; ++i)
            Step(s, in, attr, ground);
        EXPECT_NEAR(s.z - z, 4.317 * 0.1225, 0.003);
    }
}
