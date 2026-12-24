#include "TestWorld.hpp"

#include <gtest/gtest.h>

TEST(WorldPhysics, SlimeBounces) {
    Traits attr;
    TestWorld slime;
    slime.fn = [](int, int y, int) {
        auto block = y < 0 ? Full() : BlockShape{};
        block.surface = y < 0 ? 1 : 0;
        return block;
    };
    Walker state;
    state.vy = -0.5f;
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, slime);
    EXPECT_EQ(state.vy, static_cast<double>(0.5f));
    EXPECT_TRUE(state.onGround);
    EXPECT_TRUE(state.verticalCollision);
    EXPECT_FALSE(state.restitution);

    state = {};
    state.vy = -0.01f;
    Step(state, input, attr, slime);
    EXPECT_EQ(state.vy, 0);
    EXPECT_TRUE(state.onGround);
    EXPECT_TRUE(state.verticalCollision);
    state = {};
    state.vy = -100;
    Step(state, input, attr, slime);
    EXPECT_EQ(state.vy, 100);
    state = {};
    state.vy = -0.01f;
    input.sneak = true;
    Step(state, input, attr, slime);
    EXPECT_EQ(state.vy, 0);
    state = {};
    state.vy = -0.5f;
    input.sneak = false;
    input.flying = true;
    Step(state, input, attr, slime);
    EXPECT_GT(state.vy, 0);
    state = {};
    state.y = 10;
    state.restitution = bds::Float3{0.125f, 0.5f, -0.25f};
    input.flying = false;
    Step(state, input, attr, slime);
    EXPECT_EQ(state.y, 10);
    EXPECT_EQ(state.vy, 0.5);
    EXPECT_FALSE(state.restitution);

    slime.fn = [](int x, int y, int) {
        auto block = x == 0 && y == -1 ? Full() : BlockShape{};
        block.surface = 1;
        return block;
    };
    state = {};
    state.x = 1.1;
    state.z = 0.5;
    state.vy = -0.5f;
    Step(state, input, attr, slime);
    EXPECT_TRUE(state.onGround);
    EXPECT_TRUE(state.verticalCollision);
    EXPECT_EQ(state.vy, static_cast<double>(0.5f));
}

TEST(WorldPhysics, NeverEntersAWall) {
    Traits attr;
    const double starts[] = {3.3, 100.7, 1234.567, -987.654, 20000.1, -300000.3};
    const float yaws[] = {0, 33.3f, 90, 135.5f, 180, -90, -45.7f};
    for (double ox : starts)
        for (float yaw : yaws) {
            TestWorld wall;
            const int wx = static_cast<int>(std::floor(ox)) + 3, wz = static_cast<int>(std::floor(ox)) + 3;
            wall.fn = [&](int x, int y, int z) {
                if (y < 0)
                    return Full();
                return (x >= wx && y < 4) || (z >= wz && y < 4) ? Full() : BlockShape{};
            };
            Walker s;
            s.x = ox;
            s.z = ox;
            s.yaw = yaw;
            Controls in;
            in.forward = 1;
            in.sprint = true;
            Traits sprintAttributes = attr;
            sprintAttributes.speed *= 1.3f;
            bool inside = false;
            for (int i = 0; i < 160; i++) {
                if (i % 17 == 5)
                    in.jump = !in.jump;
                Step(s, in, sprintAttributes, wall);
                const Box b = BoundingBox(s, false);
                TestWorld& w = wall;
                for (int x = wx - 1; x <= wx + 1; x++)
                    for (int z = wz - 1; z <= wz + 1; z++)
                        for (int y = 0; y < 4; y++) {
                            const BlockShape sh = w.Query(x, y, z);
                            for (int k = 0; k < sh.boxes.size(); k++)
                                if (sh.boxes[k].Offset(x, y, z).Intersects(b))
                                    inside = true;
                        }
            }
            EXPECT_FALSE(inside);
        }
}

TEST(WorldPhysics, FallsToTheGround) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    s.y = 10;
    Controls in;
    for (int i = 0; i < 80; i++)
        Step(s, in, attr, flat);
    EXPECT_TRUE(s.onGround);
    EXPECT_NEAR(s.y, 0.0, 1e-6);
}

TEST(WorldPhysics, FallsLikeTheFormula) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    s.y = 200;
    Controls in;
    for (int i = 0; i < 20; i++)
        Step(s, in, attr, flat);
    double vy = 0, y = 200;
    for (int i = 0; i < 20; i++) {
        y += vy;
        vy = (vy - 0.08) * 0.98;
    }
    EXPECT_NEAR(s.y, y, 1e-3);
}

TEST(WorldPhysics, WalksAndSprintsAtTheKnownSpeed) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    Controls in;
    in.forward = 1;
    for (int i = 0; i < 60; i++)
        Step(s, in, attr, flat);
    const double z0 = s.z;
    for (int i = 0; i < 20; i++)
        Step(s, in, attr, flat);
    EXPECT_NEAR(s.z - z0, 4.317, 0.02);
    Walker t;
    in.sprint = true;
    Traits sprintAttributes = attr;
    sprintAttributes.speed *= 1.3f;
    for (int i = 0; i < 60; i++)
        Step(t, in, sprintAttributes, flat);
    const double t0 = t.z;
    for (int i = 0; i < 20; i++)
        Step(t, in, sprintAttributes, flat);
    EXPECT_NEAR(t.z - t0, 5.612, 0.03);
}

TEST(WorldPhysics, SneaksAtTheKnownSpeed) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    Controls in;
    in.sneak = true;
    in.forward = ProcessMoveInput(1, 0, in.sneak, false).forward;
    for (int i = 0; i < 60; i++)
        Step(s, in, attr, flat);
    const double z0 = s.z;
    for (int i = 0; i < 20; i++)
        Step(s, in, attr, flat);
    EXPECT_NEAR(s.z - z0, 4.317 * 0.3, 0.03);
}

TEST(WorldPhysics, SneakingFlyersStopAtTheEdge) {
    TestWorld pit;
    pit.fn = [](int x, int y, int z) {
        const bool corner = (x == -5989 && z == 1994) || (x == -5990 && z == 1995);
        return y == 40 && corner ? Full() : BlockShape{};
    };
    Walker flyer;
    flyer.x = -5989.2998046875;
    flyer.y = 41;
    flyer.z = 1994.7003173828125;
    flyer.yaw = -6.56707763671875f;
    flyer.onGround = true;
    Controls in;
    in.forward = -1;
    in.sneak = true;
    in.flying = in.creativeFlight = true;
    for (int tick = 0; tick < 6; tick++) {
        Step(flyer, in, Traits{}, pit);
        EXPECT_EQ(flyer.x, -5989.2998046875);
        EXPECT_EQ(flyer.y, 41);
        EXPECT_EQ(flyer.z, 1994.7003173828125);
        EXPECT_EQ(flyer.vx, 0);
        EXPECT_EQ(flyer.vy, 0);
        EXPECT_EQ(flyer.vz, 0);
        EXPECT_TRUE(flyer.onGround);
    }
    in.sneak = false;
    Step(flyer, in, Traits{}, pit);
    EXPECT_LT(flyer.z, 1994.7) << "a flyer who does not sneak leaves the block";
}

TEST(WorldPhysics, FlyersStayLowUnderASlab) {
    TestWorld slabs;
    slabs.fn = [](int, int y, int) {
        BlockShape shape;
        if (y == 41)
            shape.boxes.push_back({0, 0.5, 0, 1, 1, 1});
        return y == 39 ? Full() : shape;
    };
    Walker flyer;
    flyer.x = -6031.11376953125;
    flyer.y = 40;
    flyer.z = 4966.3017578125;
    flyer.onGround = true;
    Controls in;
    in.flying = in.creativeFlight = in.forceCrouch = in.flyUp = true;
    in.flyToggled = true;
    for (int tick = 0; tick < 4; ++tick) {
        Step(flyer, in, Traits{}, slabs);
        in.flyToggled = false;
        EXPECT_EQ(flyer.x, -6031.11376953125) << "the slab must not push the player away";
        EXPECT_NEAR(flyer.y, 40.01, 1e-4) << "the head rests against the slab";
    }
}

TEST(WorldPhysics, YawTurnsTheMovement) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    s.yaw = 90;
    Controls in;
    in.forward = 1;
    for (int i = 0; i < 10; i++)
        Step(s, in, attr, flat);
    EXPECT_LT(s.x, -0.5);
    EXPECT_NEAR(s.z, 0.0, 1e-6);
    Walker r;
    Controls rin;
    rin.strafe = 1;
    for (int i = 0; i < 10; i++)
        Step(r, rin, attr, flat);
    EXPECT_LT(r.x, -0.5);
}

TEST(WorldPhysics, JumpReachesTheKnownHeight) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    s.onGround = true;
    Controls in;
    in.jump = true;
    double top = 0;
    Step(s, in, attr, flat);
    in.jump = false;
    for (int i = 0; i < 30; i++) {
        top = std::max(top, s.y);
        Step(s, in, attr, flat);
    }
    EXPECT_NEAR(top, 1.2522, 0.002);
}

TEST(WorldPhysics, StopsInFrontOfAWall) {
    Traits attr;
    TestWorld wall;
    wall.fn = [](int x, int y, int z) {
        if (y < 0)
            return Full();
        if (z == 3 && y < 3)
            return Full();
        return BlockShape{};
    };
    Walker s;
    s.x = 0.5;
    s.z = 0.5;
    Controls in;
    in.forward = 1;
    in.sprint = true;
    Traits sprintAttributes = attr;
    sprintAttributes.speed *= 1.3f;
    for (int i = 0; i < 60; i++)
        Step(s, in, sprintAttributes, wall);
    EXPECT_LE(s.z, 3.0 - 0.3 + 1e-6);
    EXPECT_GT(s.z, 2.6);
    EXPECT_TRUE(s.horizontalCollision);
}

TEST(WorldPhysics, StepsOntoSlabs) {
    Traits attr;
    TestWorld steps;
    steps.fn = [](int, int y, int z) {
        if (y < 0)
            return Full();
        if (z == 3 && y == 0)
            return Slab(0.5);
        if (z == 6 && y == 0)
            return Full();
        return BlockShape{};
    };
    Walker s;
    s.x = 0.5;
    s.z = 0.5;
    Controls in;
    in.forward = 1;
    for (int i = 0; i < 70; i++)
        Step(s, in, attr, steps);
    EXPECT_TRUE(s.z > 6.0 - 0.3 - 0.05 || s.z > 5.0);
    EXPECT_LE(s.z, 6.0 - 0.3 + 1e-6);
}

TEST(WorldPhysics, SneakingStopsAtTheEdge) {
    Traits attr;
    TestWorld edge;
    edge.fn = [](int, int y, int z) {
        return (y < 0 && z < 1) ? Full() : BlockShape{};
    };
    Walker s;
    s.x = 0.5;
    s.z = 0.5;
    s.onGround = true;
    Controls in;
    in.forward = 1;
    in.sneak = true;
    for (int i = 0; i < 60; i++)
        Step(s, in, attr, edge);
    EXPECT_NEAR(s.y, 0.0, 1e-6);
    EXPECT_LT(s.z, 1.31);
    s = {};
    s.x = s.z = 0.5;
    s.onGround = true;
    in.tempted = true;
    for (int i = 0; i < 60; ++i)
        Step(s, in, attr, edge);
    EXPECT_GT(s.z, 1.31);
    EXPECT_LT(s.y, 0);
}

TEST(WorldPhysics, SinksSlowlyInWater) {
    Traits attr;
    TestWorld water;
    water.fn = [](int, int y, int) {
        BlockShape s;
        if (y < -5)
            return Full();
        s.fluid = 1;
        s.fluidLevel = 0.89f;
        return s;
    };
    Walker s;
    s.y = 0;
    Controls in;
    for (int i = 0; i < 40; i++)
        Step(s, in, attr, water);
    EXPECT_TRUE(s.inWater);
    EXPECT_GT(s.vy, -0.1);
}

TEST(WorldPhysics, Swims) {
    Traits attr;
    TestWorld water;
    water.fn = [](int, int, int) {
        BlockShape shape;
        shape.fluid = 1;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    Walker state;
    state.vx = 0.42f;
    state.vy = -0.08f;
    state.vz = 10;
    Traits enchanted;
    enchanted.waterWalkSpeedEnchant = 3;
    Step(state, Controls{}, enchanted, water);
    EXPECT_TRUE(state.inWater);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(state.vx)), 0x3e90b8d0);
    state = {};
    Controls swimming;
    swimming.swimming = true;
    Step(state, swimming, attr, water);
    EXPECT_EQ(state.vy, 0);

    Walker surfaceControl;
    surfaceControl.swimming = true;
    surfaceControl.collisionHeight = static_cast<float>(kCrawlHeight);
    surfaceControl.swimAmount = 1;
    surfaceControl.vy = 0.13f;
    Controls positiveLook = swimming;
    positiveLook.lookY = 0.5f;
    Step(surfaceControl, positiveLook, attr, water);
    EXPECT_EQ(surfaceControl.vy, 0);
    EXPECT_EQ(surfaceControl.y, 0);
    positiveLook.headInWater = true;
    Step(surfaceControl, positiveLook, attr, water);
    EXPECT_GT(surfaceControl.vy, 0);
    EXPECT_GT(surfaceControl.y, 0);

    Walker lookingUp, lookingDown;
    Controls jumpUp = swimming, jumpDown = swimming;
    jumpUp.jump = jumpDown.jump = true;
    jumpUp.headInWater = jumpDown.headInWater = true;
    jumpUp.lookY = 0.8f;
    jumpDown.lookY = -0.8f;
    for (int tick = 0; tick < 16; ++tick) {
        Step(lookingUp, jumpUp, attr, water);
        Step(lookingDown, jumpDown, attr, water);
        EXPECT_EQ(lookingUp.y, lookingDown.y);
        EXPECT_EQ(lookingUp.vy, lookingDown.vy);
    }

    Walker enteringSwim;
    enteringSwim.y = 193;
    enteringSwim.vy = -0.005f;
    Controls entry = jumpUp;
    entry.lookY = 0;
    for (int tick = 1; tick <= 14; ++tick) {
        Step(enteringSwim, entry, attr, water);

        if (tick == 1) {
            EXPECT_NEAR(enteringSwim.y, 193.035, 0.0001);
            EXPECT_NEAR(enteringSwim.vy, 0.028, 0.0000001);
        }
        if (tick == 2) {
            EXPECT_NEAR(enteringSwim.y, 193.035, 0.0001);
            EXPECT_EQ(enteringSwim.vy, 0);
        }
        if (tick == 8) {
            EXPECT_NEAR(enteringSwim.y, 193.035, 0.0001);
            EXPECT_EQ(enteringSwim.vy, 0);
        }
    }
    EXPECT_NEAR(enteringSwim.y, 193.36267, 0.001);
    EXPECT_NEAR(enteringSwim.vy, 0.094464, 0.0000001);

    TestWorld surface;
    surface.fn = [](int, int y, int) {
        BlockShape shape;
        if (y <= 0) {
            shape.fluid = 1;
            shape.fluidLevel = 1;
        }
        return shape;
    };
    Walker headAboveWater;
    headAboveWater.y = 0.65;
    headAboveWater.vy = 0.13f;
    headAboveWater.swimAmount = 1;
    headAboveWater.swimming = true;
    headAboveWater.collisionHeight = static_cast<float>(kCrawlHeight);
    Controls surfaceJump = entry;
    surfaceJump.headInWater = false;
    Step(headAboveWater, surfaceJump, attr, surface);

    EXPECT_TRUE(headAboveWater.inWater);
    EXPECT_EQ(headAboveWater.vy, 0);
    EXPECT_NEAR(headAboveWater.y, 0.65, 0.00001);

    TestWorld tunnel;
    tunnel.fn = [](int, int y, int z) {
        if (y < 0 || (z >= 2 && y == 1))
            return Full();
        BlockShape shape;
        shape.fluid = 1;
        shape.fluidLevel = 1;
        return shape;
    };
    Walker lowPose, standing;
    lowPose.z = standing.z = 0.5;
    Controls lowInput, standInput;
    lowInput.forward = standInput.forward = 1;
    lowInput.swimming = true;
    for (int tick = 0; tick < 40; ++tick) {
        Step(lowPose, lowInput, attr, tunnel);
        Step(standing, standInput, attr, tunnel);
    }
    EXPECT_GT(lowPose.z, 2.5);
    EXPECT_LT(standing.z, 1.71);
    EXPECT_TRUE(standing.horizontalCollision);

    state = {};
    swimming.forward = 1;
    swimming.movementEffects.push_back({42, 1, 1});
    const Walker beforeBoost = state;
    Step(state, swimming, attr, water);
    EXPECT_EQ(state.movementEffects[1].type, -1);
    EXPECT_GT(state.z, 0.027);
    EXPECT_LT(state.z, 0.028);
    Walker replay = beforeBoost;
    Step(replay, swimming, attr, water);
    EXPECT_EQ(replay.z, state.z);
    EXPECT_EQ(replay.vz, state.vz);
    EXPECT_EQ(replay.movementEffects[1].type, state.movementEffects[1].type);

    Traits stopped;
    stopped.underwaterSpeed = 0;
    state = {};
    swimming.movementEffects.clear();
    Step(state, swimming, stopped, water);
    EXPECT_EQ(state.z, 0);
    EXPECT_EQ(state.vz, 0);
    stopped.underwaterSpeed.reset();
    state = {};
    Step(state, swimming, stopped, water);
    EXPECT_EQ(state.z, 0);
    EXPECT_EQ(state.vz, 0);
}

namespace {
    // Water on a stone floor at y = 40.
    TestWorld Pool(int surface) {
        TestWorld pool;
        pool.fn = [surface](int, int y, int) {
            if (y < 40)
                return Full();
            BlockShape shape;
            if (y < surface) {
                shape.isAir = false;
                shape.fluid = 1;
                shape.fluidLevel = 1;
                shape.fluidDepth = 0;
            }
            return shape;
        };
        return pool;
    }

    Walker SwimmerAt(double y) {
        Walker swimmer;
        swimmer.x = swimmer.z = 0.5;
        swimmer.y = y;
        swimmer.swimming = swimmer.inWater = true;
        swimmer.collisionHeight = static_cast<float>(kCrawlHeight);
        swimmer.swimAmount = 1;
        return swimmer;
    }
}

TEST(WorldPhysics, SwimmingFlyersGoWhereTheyLook) {
    const Traits attr;
    const TestWorld pool = Pool(60);
    Controls in;
    in.flying = in.creativeFlight = in.swimming = in.headInWater = true;
    in.forward = 1;

    Walker rising = SwimmerAt(40);
    rising.onGround = true;
    in.lookY = 0.02444538287818432f;
    Step(rising, in, attr, pool);
    EXPECT_EQ(static_cast<float>(rising.vy), 0.019067397341132164f) << "what a server answered";
    EXPECT_FLOAT_EQ(static_cast<float>(rising.y), 40.03178f);

    Walker diving = SwimmerAt(40);
    diving.onGround = true;
    in.jump = true;
    in.lookY = -0.5f;
    for (int tick = 0; tick < 10; ++tick)
        Step(diving, in, attr, pool);
    EXPECT_EQ(diving.y, 40) << "looking down beats the jump key";
    EXPECT_TRUE(diving.onGround);

    Walker surfacing = SwimmerAt(45);
    surfacing.vy = 0.1f;
    in.jump = false;
    in.headInWater = false;
    in.lookY = 0.5f;
    Step(surfacing, in, attr, pool);
    EXPECT_EQ(surfacing.vy, 0) << "a flyer whose mouth is in the air stays at the surface";
}

TEST(WorldPhysics, SwimmingFlyersStayFlat) {
    TestWorld tunnel;
    tunnel.fn = [](int, int y, int) {
        if (y != 40)
            return Full();
        BlockShape shape;
        shape.isAir = false;
        shape.fluid = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    Controls in;
    in.flying = in.swimming = in.headInWater = true;
    in.forward = 1;
    Walker swimmer = SwimmerAt(40);
    for (int tick = 0; tick < 20; ++tick)
        Step(swimmer, in, Traits{}, tunnel);
    EXPECT_TRUE(swimmer.swimming);
    EXPECT_EQ(swimmer.collisionHeight, static_cast<float>(kCrawlHeight));
    EXPECT_GT(swimmer.z, 2) << "a flat flyer passes a gap of one block";
}

TEST(WorldPhysics, SneakingPullsDownBeforeTheSwimSteers) {
    Walker swimmer = SwimmerAt(45);
    Controls in;
    in.swimming = in.headInWater = in.sneak = true;
    in.lookY = -1;
    Step(swimmer, in, Traits{}, Pool(60));
    const float pulled = 0.0f - 0.04f;
    const float steered = pulled + (-1.0f - pulled) * 0.085f;
    EXPECT_EQ(static_cast<float>(swimmer.vy), steered * 0.8f);
}

TEST(WorldPhysics, FliesUp) {
    Traits attr;
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    Walker s;
    s.y = 20;
    Controls in;
    in.flying = true;
    for (int i = 0; i < 20; i++)
        Step(s, in, attr, flat);
    EXPECT_NEAR(s.y, 20.0, 1e-9);
    in.flyUp = true;
    for (int i = 0; i < 20; i++)
        Step(s, in, attr, flat);
    EXPECT_GT(s.y, 21.5);
}

TEST(WorldPhysics, CreativeFlightMatchesTheServer) {
    TestWorld flat;
    flat.fn = [](int, int y, int) {
        return y < 0 ? Full() : BlockShape{};
    };
    struct NativeFlightCase {
        float velocity, speed;
        bool hover, creative, up, down, upSlow, downSlow;
        uint32_t expected;
    };
    const NativeFlightCase cases[] = {
#include "../data/flight-control-native.inc"
    };
    for (const auto& c : cases) {
        const float actual =
            bds::FlyingControl(c.velocity, c.speed, c.hover, c.creative, c.up, c.down, c.upSlow, c.downSlow);
        EXPECT_EQ(std::bit_cast<uint32_t>(actual), c.expected);
    }
    struct NativeFlightFrictionCase {
        float coefficient;
        std::optional<float> override, airDrag;
        float velocity;
        uint32_t expected;
    };
    const NativeFlightFrictionCase frictionCases[] = {
#include "../data/flight-friction-native.inc"
    };
    for (const auto& c : frictionCases) {
        const float retention = bds::FlyingHorizontalRetention(c.coefficient, c.override, c.airDrag);
        const float actual = bds::DampComponent(c.velocity, retention);
        EXPECT_EQ(std::bit_cast<uint32_t>(actual), c.expected);
    }
    float fall = 9;
    EXPECT_EQ(bds::FlyingVerticalDrag(1, fall), 0.6f);
    EXPECT_EQ(fall, 0);
    EXPECT_EQ(bds::FlyingVerticalDrag(1, fall, 0), 1);
    EXPECT_EQ(bds::FlyingVerticalDrag(1, fall, 10), 0);
    EXPECT_EQ(bds::FlyingVerticalDrag(1, fall, -1), 1);

    Controls flight;
    flight.flying = flight.noClip = flight.creativeFlight = true;
    flight.forward = 1;
    Traits flightAttr;
    flightAttr.airDrag = 0;
    Walker original;
    original.y = 20;
    Walker replay = original;
    for (int tick = 0; tick < 80; ++tick) {
        flight.flyUp = tick < 20;
        Step(original, flight, flightAttr, flat);
        Step(replay, flight, flightAttr, flat);
        EXPECT_EQ(original.y, replay.y);
        EXPECT_EQ(original.vy, replay.vy);
        EXPECT_EQ(original.z, replay.z);
        EXPECT_EQ(original.vz, replay.vz);
    }
    flightAttr.flySpeed = flightAttr.verticalFlySpeed = 0;
    original = {};
    original.y = 20;
    flight.flyUp = true;
    Step(original, flight, flightAttr, flat);
    EXPECT_EQ(original.z, 0);
    EXPECT_EQ(original.y, 20);
}
