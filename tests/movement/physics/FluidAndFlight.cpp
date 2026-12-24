#include "TestWorld.hpp"

#include <gtest/gtest.h>

TEST(FluidPhysics, EnteringWaterSplashesOnce) {
    Traits attr;
    TestWorld world;
    uint8_t fluid = 1;
    world.fn = [&](int, int, int) {
        BlockShape shape;
        shape.fluid = fluid;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    Walker state;
    state.fallDistance = 20;
    Step(state, Controls{}, attr, world);
    EXPECT_TRUE(state.inWater);
    EXPECT_FALSE(state.inLava);
    EXPECT_EQ(state.fallDistance, 0);
    state.fallDistance = 4;
    Step(state, Controls{}, attr, world);
    EXPECT_TRUE(state.inWater);
    EXPECT_EQ(state.fallDistance, 0.005f);
    fluid = 2;
    Step(state, Controls{}, attr, world);
    EXPECT_FALSE(state.inWater);
    EXPECT_TRUE(state.inLava);
    fluid = 1;
    Step(state, Controls{}, attr, world);
    EXPECT_TRUE(state.inWater);
    EXPECT_FALSE(state.inLava);
    fluid = 0;
    Step(state, Controls{}, attr, world);
    EXPECT_FALSE(state.inWater);
    EXPECT_FALSE(state.inLava);

    world.fn = [](int x, int, int) {
        BlockShape shape;
        shape.fluid = x < 1 ? 1 : 2;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    state = {};
    state.x = 1;
    Step(state, Controls{}, attr, world);
    EXPECT_FALSE(state.inWater);
    EXPECT_TRUE(state.inLava);

    world.fn = [](int, int y, int) {
        BlockShape shape;
        if (y == 0) {
            shape.fluid = 1;
            shape.fluidLevel = 0.125f;
            shape.fluidDepth = 0;
        }
        return shape;
    };
    state = {};
    state.y = 0.5f;
    Step(state, Controls{}, attr, world);
    EXPECT_TRUE(state.inWater);
}

TEST(FluidPhysics, HoneySlowsTheSlide) {
    Traits attr;
    TestWorld honey;
    bool wet = false;
    bool secondContact = false;
    honey.fn = [&](int x, int y, int z) {
        BlockShape shape;
        shape.honey = (x == 0 || (secondContact && x == 1)) && y == 0 && z == 0;
        if (wet && shape.honey) {
            shape.fluid = 1;
            shape.fluidLevel = 1;
        }
        return shape;
    };
    Controls input;
    input.gravity.hasGravity = false;
    Walker state;
    state.x = 1.25;
    state.y = 1;
    state.z = 0.5;
    state.vy = -0.5;
    state.fallDistance = 10;
    Step(state, input, attr, honey);
    EXPECT_EQ(state.vy, static_cast<double>(-0.12f));
    EXPECT_EQ(state.fallDistance, 0);
    state = {};
    wet = true;
    state.x = 1.25;
    state.y = 0.5;
    state.z = 0.5;
    state.vy = -0.5;
    Step(state, input, attr, honey);
    EXPECT_TRUE(state.inWater);
    EXPECT_LT(state.vy, -0.12f);
    wet = false;
    state = {};
    state.x = state.z = 0.5;
    state.vx = 0.1f;
    Step(state, input, attr, honey);
    EXPECT_NEAR(state.vx, 0.0364, 1e-8);
    secondContact = true;
    state = {};
    state.x = 0.95;
    state.z = 0.5;
    state.vx = 0.1f;
    Step(state, input, attr, honey);
    EXPECT_NEAR(state.vx, 0.01456, 1e-8);
}

TEST(FluidPhysics, JumpHeightFollowsAttributeAndBlock) {
    TestWorld empty;
    empty.fn = [](int, int, int) {
        return BlockShape{};
    };
    Controls input;
    input.jump = true;
    input.gravity.hasGravity = false;
    Walker state;
    state.onGround = true;
    state.x = 2;
    state.z = -3;
    Traits custom;
    custom.jumpHeight = 0;
    Step(state, input, custom, empty);
    EXPECT_EQ(state.y, 0);
    state = {};
    state.onGround = true;
    custom.jumpHeight = 0.125f;
    Step(state, input, custom, empty);
    EXPECT_EQ(state.y, 0.125f);
    empty.fn = [](int, int y, int) {
        BlockShape shape;
        if (y == -1)
            shape.jumpProperties = uint64_t{1} << 43;
        return shape;
    };
    state = {};
    state.onGround = true;
    Step(state, input, custom, empty);
    EXPECT_EQ(state.y, static_cast<double>(0.125f * 0.6f));
    state = {};
    state.onGround = true;
    input.gravity.overScaffolding = true;
    input.gravity.descendThroughBlock = true;
    Step(state, input, custom, empty);
    EXPECT_EQ(state.y, 0);
    EXPECT_EQ(state.jumpDelay, 0);
    state = {};
    state.onGround = true;
    input.gravity.overScaffolding = false;
    Step(state, input, custom, empty);
    EXPECT_EQ(state.y, static_cast<double>(0.125f * 0.6f));
}

TEST(FluidPhysics, StuckAndRestitutionLastOneTick) {
    Traits attr;
    TestWorld empty;
    empty.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker state;
    state.vx = 1;
    state.stuckX = std::bit_cast<float>(uint32_t{1});
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, empty);
    EXPECT_EQ(state.vx, 0);
    EXPECT_EQ(state.vy, 0);
    EXPECT_EQ(state.vz, 0);
    EXPECT_EQ(state.stuckX, 0);
    EXPECT_EQ(state.stuckY, 0);
    EXPECT_EQ(state.stuckZ, 0);
    state = {};
    state.stuckX = 0.25f;
    state.stuckY = 0.05f;
    state.stuckZ = 0.25f;
    state.restitution = bds::Float3{1, 2, 3};
    Step(state, input, attr, empty);
    EXPECT_EQ(state.vx, static_cast<double>(0.91f));
    EXPECT_EQ(state.vy, 2);
    EXPECT_GT(state.vz, 2.72);
    EXPECT_LT(state.vz, 2.74);

    TestWorld web;
    web.fn = [](int, int, int) {
        BlockShape shape;
        shape.web = true;
        return shape;
    };
    state = {};
    state.fallDistance = 10;
    Step(state, input, attr, web);
    EXPECT_EQ(state.stuckX, 0.25f);
    EXPECT_EQ(state.stuckY, 0.05f);
    EXPECT_EQ(state.stuckZ, 0.25f);
    EXPECT_EQ(state.fallDistance, 0);
    TestWorld supportedWeb;
    supportedWeb.fn = [](int, int y, int) {
        if (y < 0)
            return Full();
        BlockShape shape;
        shape.web = true;
        return shape;
    };
    state = {};
    state.onGround = true;
    state.vx = 1;
    state.stuckX = state.stuckZ = 0.25f;
    state.stuckY = 0.05f;
    input.sneak = true;
    Step(state, input, attr, supportedWeb);
    EXPECT_GT(state.x, 0.2);
    EXPECT_EQ(state.vx, 0);
    input.sneak = false;
    input.flying = true;
    state = {};
    Step(state, input, attr, web);
    EXPECT_EQ(state.stuckX, 0.25f);
    EXPECT_EQ(state.stuckY, 0.05f);
    EXPECT_EQ(state.stuckZ, 0.25f);
    input.creativeFlight = true;
    state = {};
    Step(state, input, attr, web);
    EXPECT_EQ(state.stuckX, 0);
    EXPECT_EQ(state.stuckY, 0);
    EXPECT_EQ(state.stuckZ, 0);
    web.ready = [](int, int) {
        return false;
    };
    state = {};
    input.flying = false;
    input.creativeFlight = false;
    Step(state, input, attr, web);
    EXPECT_EQ(state.stuckX, 0);
    EXPECT_EQ(state.stuckY, 0);
    EXPECT_EQ(state.stuckZ, 0);
}

TEST(FluidPhysics, TheWebHoldsAFlyerOnTheFirstTickOfTheFlight) {
    TestWorld web;
    web.fn = [](int, int, int) {
        BlockShape shape;
        shape.web = true;
        return shape;
    };
    Walker state;
    state.y = 44.520999908447266;
    state.vy = -0.0784000009298324585;
    Controls input;
    input.flying = input.flyToggled = input.creativeFlight = input.flyUp = true;
    Step(state, input, Traits{}, web);
    EXPECT_EQ(state.stuckY, 0.05f) << "the web still caught the player who took off";
    input.flyToggled = false;
    const double before = state.y, wanted = state.vy + 0.15f;
    Step(state, input, Traits{}, web);
    EXPECT_NEAR(state.y - before, wanted * 0.05, 1e-5);
    EXPECT_EQ(state.vy, 0);
    EXPECT_EQ(state.stuckY, 0) << "from now on the web lets the flyer go";
}

TEST(FluidPhysics, ScaffoldingPullsASneakingFlyerDown) {
    TestWorld empty;
    empty.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker state;
    Controls input;
    input.flying = input.creativeFlight = true;
    input.sneak = input.overDescendableBlock = true;
    Step(state, input, Traits{}, empty);
    EXPECT_FLOAT_EQ(static_cast<float>(state.y), -0.15f);
}

TEST(FluidPhysics, LevitationGravityAndSlowFalling) {
    Traits attr;
    TestWorld empty;
    empty.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker state;
    Traits effects;
    effects.levitation = 1;
    Step(state, Controls{}, effects, empty);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(state.vy)), 0x3c20902e);
    state = {};
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, empty);
    EXPECT_EQ(state.vy, 0);
    state = {};
    input.gravity.hasGravity = true;
    input.gravity.inScaffolding = true;
    input.gravity.descendThroughBlock = true;
    Step(state, input, attr, empty);
    EXPECT_EQ(state.vy, 0);
    state = {};
    state.vy = -0.42f;
    state.fallDistance = 11.25f;
    effects = {};
    effects.slowFalling = true;
    Step(state, Controls{}, effects, empty);
    EXPECT_EQ(state.fallDistance, 0);
    state = {};
    state.fallDistance = 11.25f;
    input = {};
    input.flying = true;
    Step(state, input, attr, empty);
    EXPECT_EQ(state.fallDistance, 0);
}

TEST(FluidPhysics, SlowFallingStartsOnTheWayDown) {
    Traits attr;
    // Native ordinary tick order is jump, movement/collision, levitation, gravity, drag.
    // Slow Falling therefore does not replace gravity during upward jump travel, or
    // after a floor/ceiling collision has resolved the vertical velocity to zero.
    TestWorld ground;
    ground.fn = [](int, int y, int) {
        return y == 0 ? Full() : BlockShape{};
    };
    Walker normal;
    normal.x = normal.z = 0.5;
    normal.y = 1;
    normal.onGround = true;
    Step(normal, Controls{}, attr, ground);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(normal.vy)), 0xbda0902e);
    Walker slow = normal;
    Traits slowAttributes;
    slowAttributes.slowFalling = true;
    Controls jump;
    jump.jump = true;
    EXPECT_TRUE(Step(normal, jump, attr, ground));
    EXPECT_TRUE(Step(slow, jump, slowAttributes, ground));
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(slow.vy)), 0x3eaa9930);
    EXPECT_EQ(normal.y, slow.y);
    EXPECT_EQ(normal.vy, slow.vy);
    for (int frame = 0; frame < 5; ++frame) {
        Step(normal, Controls{}, attr, ground);
        Step(slow, Controls{}, slowAttributes, ground);
        EXPECT_EQ(normal.y, slow.y);
        EXPECT_EQ(normal.vy, slow.vy);
    }
    Step(normal, Controls{}, attr, ground);
    Step(slow, Controls{}, slowAttributes, ground);
    EXPECT_LT(slow.vy, 0);
    EXPECT_GT(slow.vy, normal.vy);
    EXPECT_EQ(slow.fallDistance, 0);

    Walker landing;
    landing.x = landing.z = 0.5;
    landing.y = 1.1;
    landing.vy = -0.2f;
    landing.fallDistance = 4;
    Step(landing, Controls{}, slowAttributes, ground);
    EXPECT_TRUE(landing.onGround);
    EXPECT_NEAR(landing.y, 1, 0.000001);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(landing.vy)), 0xbda0902e);
    EXPECT_EQ(landing.fallDistance, 0);

    TestWorld ceiling;
    ceiling.fn = [](int, int y, int) {
        return y == 0 || y == 3 ? Full() : BlockShape{};
    };
    Walker blocked = landing;
    EXPECT_TRUE(Step(blocked, jump, slowAttributes, ceiling));
    EXPECT_TRUE(blocked.verticalCollision);
    EXPECT_FALSE(blocked.onGround);
    EXPECT_NEAR(blocked.y, 1.2, 0.000001);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(blocked.vy)), 0xbda0902e);

    Walker levitating = landing;
    slowAttributes.levitation = 1;
    EXPECT_TRUE(Step(levitating, jump, slowAttributes, ground));
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(levitating.vy)), 0x3ead9be5);
}

TEST(FluidPhysics, SlowFallingChangesNothingInFluids) {
    TestWorld fluidWorld;
    uint8_t fluid = 1;
    fluidWorld.fn = [&](int, int, int) {
        BlockShape shape;
        shape.fluid = fluid;
        shape.fluidLevel = 1;
        shape.fluidDepth = 0;
        return shape;
    };
    for (fluid = 1; fluid <= 2; ++fluid) {
        for (const bool jumping : {false, true}) {
            for (const int levitation : {0, 1}) {
                Walker normal;
                normal.y = 10;
                normal.vy = -0.2f;
                Walker slow = normal;
                Traits ordinary;
                ordinary.levitation = levitation;
                Traits withSlow = ordinary;
                withSlow.slowFalling = true;
                Controls input;
                input.jump = jumping;
                Step(normal, input, ordinary, fluidWorld);
                Step(slow, input, withSlow, fluidWorld);
                EXPECT_EQ(normal.y, slow.y);
                EXPECT_EQ(normal.vy, slow.vy);
                EXPECT_TRUE(fluid == 1 ? slow.inWater : slow.inLava);
            }
        }
    }
}

TEST(FluidPhysics, SpeedIsLimitedPerTick) {
    Traits attr;
    TestWorld empty;
    empty.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker state;
    state.vx = 100;
    Step(state, Controls{}, attr, empty);
    EXPECT_EQ(state.x, 16.0);
    EXPECT_EQ(state.vx, 91.0);
    state = {};
    state.vx = 100;
    Controls flying;
    flying.flying = true;
    Step(state, flying, attr, empty);
    EXPECT_EQ(state.x, 16.0);
    EXPECT_GT(state.vx, 60.0);
}

TEST(FluidPhysics, UnloadedChunksBlockWithoutStopping) {
    Traits attr;
    TestWorld wall;
    wall.fn = [](int x, int, int) {
        return x == 1 ? Full() : BlockShape{};
    };
    Walker blocked;
    blocked.x = 0.5;
    blocked.vx = 1;
    Walker preserved = blocked;
    Controls input;
    input.gravity.hasGravity = false;
    Step(blocked, input, attr, wall);
    wall.ready = [](int x, int) {
        return x >= 0;
    };
    Step(preserved, input, attr, wall);
    EXPECT_EQ(blocked.vx, 0);
    EXPECT_EQ(preserved.vx, static_cast<double>(0.91f));
    EXPECT_EQ(blocked.x, preserved.x);
    EXPECT_TRUE(blocked.horizontalCollision);
    EXPECT_TRUE(blocked.collision);
    EXPECT_TRUE(preserved.horizontalCollision);
    EXPECT_TRUE(preserved.collision);
    wall.ready = {};
    Walker flying = {};
    flying.onGround = true;
    flying.horizontalCollision = true;
    flying.verticalCollision = true;
    flying.collision = true;
    input = {};
    input.flying = input.noClip = true;
    Step(flying, input, attr, wall);
    EXPECT_TRUE(flying.onGround);
    EXPECT_TRUE(flying.horizontalCollision);
    EXPECT_TRUE(flying.verticalCollision);
    EXPECT_TRUE(flying.collision);
    input.noClip = false;
    flying.horizontalCollision = flying.verticalCollision = flying.collision = false;
    Step(flying, input, attr, wall);

    EXPECT_FALSE(flying.onGround);
    EXPECT_GT(flying.vy, 0);
}

TEST(FluidPhysics, GlidingMatchesTheServer) {
    Traits attr;
    TestWorld empty;
    empty.fn = [](int, int, int) {
        return BlockShape{};
    };
    Walker state;
    state.fallDistance = 11.25f;
    Controls gliding;
    gliding.gliding = true;
    gliding.movementEffects.push_back({42, 1, 0});
    Step(state, gliding, attr, empty);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(state.vx)), 0x339e264e);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(state.vy)), 0xbc1081c3);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(state.vz)), 0x3f57a6f1);
    EXPECT_EQ(std::bit_cast<uint32_t>(state.fallDistance), 0x3f812104);
    EXPECT_EQ(state.movementEffects[0].type, -1);
    for (const auto& [level, expected] :
         std::array<std::pair<int, uint32_t>, 2>{{{1, 0x3b40f01e}, {2, 0x3c541312}}}) {
        Walker lifted;
        lifted.fallDistance = 11.25f;
        Traits levitation;
        levitation.levitation = level;
        Step(lifted, gliding, levitation, empty);
        EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(lifted.vy)), expected);
        EXPECT_EQ(lifted.x, state.x);
        EXPECT_EQ(lifted.y, state.y);
        EXPECT_EQ(lifted.z, state.z);
        EXPECT_EQ(lifted.vx, state.vx);
        EXPECT_EQ(lifted.vz, state.vz);
        EXPECT_EQ(lifted.fallDistance, state.fallDistance);
    }
    gliding.movementEffects.clear();
    gliding.pitch = -30;
    state.yaw = 45;
    Step(state, gliding, attr, empty);
    EXPECT_EQ(state.previousRotation.pitch, -30);
    EXPECT_EQ(state.previousRotation.yaw, 45);
}

TEST(FluidPhysics, LevitationActsAfterTheGlideCollision) {
    // Glide applies its own drag before collision; the later levitation system
    // acts on the resolved vertical velocity without ordinary vertical drag.
    TestWorld ceiling;
    ceiling.fn = [](int, int y, int) {
        return y == 65 ? Full() : BlockShape{};
    };
    Walker state;
    state.x = state.z = 0.5;
    state.y = 64.25;
    state.vy = 0.4f;
    Controls input;
    input.gliding = true;
    input.gravity.hasGravity = false;
    Traits levitation;
    levitation.levitation = 1;
    Step(state, input, levitation, ceiling);
    EXPECT_TRUE(state.verticalCollision);
    EXPECT_FALSE(state.onGround);
    EXPECT_EQ(std::bit_cast<uint32_t>(static_cast<float>(state.vy)), 0x3c23d70a);
}

TEST(FluidPhysics, WaitsAtUnloadedChunks) {
    Traits attr;
    TestWorld loaded;
    loaded.fn = [](int, int, int) {
        return BlockShape{};
    };
    loaded.ready = [](int x, int) {
        return x == 0;
    };
    Walker state;
    state.x = 15.5;
    state.z = 8;
    state.y = 500;
    state.vx = 1;
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, loaded);
    EXPECT_LT(state.x, 16);
    EXPECT_TRUE(state.horizontalCollision);
    EXPECT_EQ(state.vx, static_cast<double>(0.91f));
    loaded.ready = [](int, int) {
        return true;
    };
    Step(state, input, attr, loaded);
    EXPECT_GT(state.x, 16);
    EXPECT_FALSE(state.horizontalCollision);
}

TEST(FluidPhysics, StopsBelowTheWorld) {
    Traits attr;
    TestWorld bounded;
    bounded.fn = [](int, int, int) {
        return BlockShape{};
    };
    bounded.limits = {-64, 320};
    Walker state;
    state.x = state.z = 8;
    state.y = -103.9f;
    state.vy = -1;
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, bounded);
    EXPECT_EQ(state.y, -104);
    EXPECT_TRUE(state.onGround);
    EXPECT_TRUE(state.verticalCollision);
    EXPECT_EQ(state.vy, 0);
}

TEST(FluidPhysics, UsesEveryBoxOfABlock) {
    Traits attr;
    TestWorld complex;
    complex.fn = [](int x, int y, int z) {
        BlockShape shape;
        if (x == 0 && y == 0 && z == 0) {
            shape.boxes.resize(31, Box{-10, 0, 0, -9, 1, 1});
            shape.boxes.push_back({0, 0, 0, 1, 1, 1});
        }
        return shape;
    };
    Walker state;
    state.x = 1.5;
    state.z = 0.5;
    state.vx = -1;
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, complex);
    EXPECT_TRUE(state.horizontalCollision);
    EXPECT_GT(state.x, 1);
    EXPECT_EQ(state.vx, 0);
}

TEST(FluidPhysics, UsesTheRandomBlockOffset) {
    Traits attr;
    TestWorld shifted;
    shifted.fn = [](int x, int y, int z) {
        BlockShape shape;
        if (x == 1 && y == 0 && z == 0) {
            shape.boxes.push_back({0.5, 0, 0, 1, 1, 1});
            shape.randomOffset = bds::BlockRandomOffset{};
            shape.randomOffset->axes[0] = {-0.125f, -0.125f, 0};
        }
        return shape;
    };
    Walker state;
    state.x = -0.5;
    state.z = 0.5;
    state.vx = 1;
    Controls input;
    input.gravity.hasGravity = false;
    Step(state, input, attr, shifted);
    EXPECT_TRUE(state.horizontalCollision);
    EXPECT_LT(state.x, 0.5);
    EXPECT_EQ(state.vx, 0);
}
