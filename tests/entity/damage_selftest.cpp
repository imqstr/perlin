#include "client/systems/player/DamageEffect.hpp"

#include <gtest/gtest.h>
#include <cmath>

namespace {
    using perlin::DamageEffect;
    using perlin::JavaSin;

    bool Identity(const glm::mat4& m) {
        for (int c = 0; c < 4; c++)
            for (int r = 0; r < 4; r++)
                if (std::fabs(m[c][r] - (c == r ? 1.0f : 0.0f)) > 1e-6f)
                    return false;
        return true;
    }

    float Angle(const glm::mat4& m) {
        const float trace = m[0][0] + m[1][1] + m[2][2];
        return std::acos(std::fmax(-1.0f, std::fmin(1.0f, (trace - 1.0f) * 0.5f))) * 57.29578f;
    }
}

TEST(Damage, JavaSineTable) {
    EXPECT_LT(std::fabs(JavaSin(0.0f)), 1e-6f);
    EXPECT_NEAR(JavaSin(1.5707964f), 1.0f, 1e-3f);
}

TEST(Damage, HurtTiltsTheView) {
    DamageEffect fx;
    EXPECT_TRUE(Identity(fx.ViewMatrix(0.0f, 100)));

    fx.Hurt(0.0f);
    EXPECT_TRUE(fx.Active());
    EXPECT_LT(Angle(fx.ViewMatrix(0.0f, 100)), 0.01f);

    float peak = 0.0f;
    for (int tick = 0; tick < 10; tick++) {
        for (float partial = 0.0f; partial < 1.0f; partial += 0.1f)
            peak = std::fmax(peak, Angle(fx.ViewMatrix(partial, 100)));
        fx.Tick();
    }
    EXPECT_GT(peak, 11.0f);
    EXPECT_LE(peak, 14.01f);
    EXPECT_FALSE(fx.Active());
    EXPECT_TRUE(Identity(fx.ViewMatrix(0.0f, 100)));
}

TEST(Damage, TiltFollowsItsSetting) {
    DamageEffect half, full, none;
    half.Hurt(90.0f);
    full.Hurt(90.0f);
    none.Hurt(90.0f);
    for (int i = 0; i < 4; i++) {
        half.Tick();
        full.Tick();
        none.Tick();
    }
    const float a100 = Angle(full.ViewMatrix(0.5f, 100)), a50 = Angle(half.ViewMatrix(0.5f, 50));
    EXPECT_GT(a100, 1.0f);
    EXPECT_NEAR(a50, a100 * 0.5f, 0.05f);
    EXPECT_TRUE(Identity(none.ViewMatrix(0.5f, 0)));
}

TEST(Damage, TiltFollowsTheDirection) {
    DamageEffect ahead, side;
    ahead.Hurt(0.0f);
    side.Hurt(90.0f);
    for (int i = 0; i < 4; i++) {
        ahead.Tick();
        side.Tick();
    }
    const glm::mat4 r0 = ahead.ViewMatrix(0.0f, 100), r90 = side.ViewMatrix(0.0f, 100);
    EXPECT_GT(std::fabs(r0[0][1]), 0.05f);
    EXPECT_LT(std::fabs(r0[1][2]), 1e-5f);
    EXPECT_GT(std::fabs(r90[1][2]), 0.05f);
    EXPECT_LT(std::fabs(r90[0][1]), 1e-5f);
}

TEST(Damage, RedirectOnlyMovesFreshHits) {
    DamageEffect late;
    late.Hurt(0.0f);
    late.Redirect(90.0f);
    DamageEffect sideways;
    sideways.Hurt(90.0f);
    EXPECT_EQ(late.ViewMatrix(0.5f, 100), sideways.ViewMatrix(0.5f, 100));
    for (int i = 0; i < 5; i++)
        late.Tick();
    const glm::mat4 before = late.ViewMatrix(0.0f, 100);
    late.Redirect(0.0f);
    const glm::mat4 after = late.ViewMatrix(0.0f, 100);
    EXPECT_NEAR(before[1][2], after[1][2], 1e-7f);
}
