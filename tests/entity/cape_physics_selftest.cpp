#include "client/systems/entity/CapePhysics.hpp"

#include <gtest/gtest.h>

#include <initializer_list>

using perlin::CapeChain;
using perlin::CapeTick;

namespace {
    // Ticks a standing player and draws one frame of every tick.
    void rest(CapeChain& cape, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            cape.Tick({});
            cape.Sample(0.5f, false, 0.0f, 0.0f, 0.05f);
        }
    }

    CapeChain pushed() {
        CapeChain cape;
        for (int i = 0; i < 30; ++i) {
            cape.Tick({.cloakX = 0.4f, .cloakZ = -0.7f, .moveZ = 0.2f});
        }
        rest(cape, 200);
        return cape;
    }
}

TEST(CapePhysics, HangsTheSameAtEveryMomentOfATick) {
    const CapeChain still = pushed();
    CapeChain early = still, late = still;
    for (int frame = 0; frame < 20; ++frame) {
        early.Sample(0.0f, false, 0.0f, 0.0f, 0.004f);
        late.Sample(0.97f, false, 0.0f, 0.0f, 0.004f);
    }
    EXPECT_EQ(early.pitch, late.pitch);
    EXPECT_EQ(early.roll, late.roll);
}

TEST(CapePhysics, MovesAgainAfterItHungStill) {
    const CapeChain still = pushed();
    for (const CapeTick& tick :
         {CapeTick{.cloakX = 0.5f, .cloakZ = -0.5f}, CapeTick{.crouching = true}, CapeTick{.moveY = -0.4f}}) {
        CapeChain cape = still;
        for (int i = 0; i < 3; ++i) {
            cape.Tick(tick);
            cape.Sample(1.0f, false, 0.0f, 0.0f, 0.05f);
        }
        EXPECT_NE(cape.pitch, still.pitch);
    }
}

TEST(CapePhysics, FollowsTheStyleAndTheWindWhileItHangsStill) {
    const CapeChain still = pushed();
    CapeChain plain = still, shoulders = still, wind = still;
    plain.Sample(0.5f, false, 1.0f, 0.0f, 0.05f);
    shoulders.Sample(0.5f, true, 1.0f, 0.0f, 0.05f);
    wind.Sample(0.5f, false, 1.0f, 1.0f, 0.05f);
    EXPECT_NE(plain.pitch, shoulders.pitch);
    EXPECT_NE(plain.pitch, wind.pitch);
}
