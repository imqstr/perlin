#include "client/systems/multiplayer/MovementSpeedEffect.hpp"
#include "world/movement/PlayerPhysics.hpp"

#include <gtest/gtest.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
    using Modifier = perlin::proto::PlayerAttributesEntryModifiersEntry;
    using perlin::physics::bds::kEffectSpeedModifiers;
    using perlin::MovementSpeedEffect;

    Modifier Sprint() {
        Modifier m;
        m.id = "d208fc00-42aa-4aad-9276-d5446530de43";
        m.name = "Sprinting speed boost";
        m.amount = 0.3f;
        m.operation = 2;
        m.operand = 2;
        return m;
    }

    float Speed(const std::vector<Modifier>& modifiers, float base = 0.1f) {
        std::vector<perlin::physics::AttributeModifierValue> values;
        for (const auto& m : modifiers)
            values.push_back({m.amount, m.operation, m.operand});
        std::array<float, 2> limits{};
        return perlin::physics::RecalculateAttribute({0.0f, 3.4028235e38f, base}, values, base, limits);
    }

    // A server that sends only the final movement value (PocketMine and most custom cores):
    // the modifier list is empty, so the effect's modifier exists only on the client.
    TEST(MovementSpeedEffect, AddsTheModifierTheServerLeavesOut) {
        const auto& speed = kEffectSpeedModifiers[0];
        std::vector<Modifier> modifiers;
        MovementSpeedEffect state;
        EXPECT_TRUE(state.Sync(modifiers, speed, 2))
            << "speed II adds its modifier when the server sent none";
        EXPECT_TRUE(state.owned);
        ASSERT_EQ(modifiers.size(), 1);
        EXPECT_EQ(modifiers[0].operation, 2) << "speed II multiplies the total by 1.4";
        EXPECT_EQ(modifiers[0].operand, 2);
        EXPECT_NEAR(modifiers[0].amount, 0.4f, 1e-6f);
        EXPECT_NEAR(Speed(modifiers), 0.14f, 1e-6f) << "speed II walks 40% faster";
        modifiers.push_back(Sprint());
        EXPECT_NEAR(Speed(modifiers), 0.1f * 1.4f * 1.3f, 1e-6f) << "speed II survives sprinting";

        EXPECT_FALSE(state.Sync(modifiers, speed, 2)) << "an unchanged level changes nothing";
        EXPECT_TRUE(state.Sync(modifiers, speed, 1)) << "a new level updates the added modifier";
        EXPECT_NEAR(modifiers[0].amount, 0.2f, 1e-6f);
        EXPECT_TRUE(state.Sync(modifiers, speed, 0)) << "removing the effect removes only its modifier";
        EXPECT_FALSE(state.owned);
        EXPECT_EQ(modifiers.size(), 1);
        EXPECT_NEAR(Speed(modifiers), 0.13f, 1e-6f);

        const auto& slowness = kEffectSpeedModifiers[1];
        modifiers.clear();
        EXPECT_TRUE(state.Sync(modifiers, slowness, 1)) << "slowness I takes 15% off";
        EXPECT_NEAR(Speed(modifiers), 0.085f, 1e-6f);
    }

    TEST(MovementSpeedEffect, SnapshotReplacesTheModifier) {
        for (const auto& effect : kEffectSpeedModifiers) {
            MovementSpeedEffect state;
            std::vector<Modifier> modifiers;
            EXPECT_TRUE(state.Sync(modifiers, effect, 1)) << "effect starts before the movement update";
            const float adjusted = Speed(modifiers);
            modifiers.clear();
            state.owned = false;
            EXPECT_FALSE(state.Sync(modifiers, effect, 1))
                << "an unchanged effect cannot recreate a modifier removed by the server";
            EXPECT_TRUE(modifiers.empty());
            modifiers.push_back(Sprint());
            EXPECT_FALSE(state.Sync(modifiers, effect, 1))
                << "sprinting applies only its own multiplier to the adjusted base";
            EXPECT_NEAR(Speed(modifiers, adjusted), adjusted * 1.3f, 1e-6f);
            EXPECT_FALSE(state.Sync(modifiers, effect, 0))
                << "expiration leaves the replacement snapshot alone";
            EXPECT_EQ(modifiers.size(), 1);
            EXPECT_TRUE(state.Sync(modifiers, effect, 1))
                << "a new application of the same effect adds its modifier again";
            EXPECT_EQ(modifiers.size(), 2);
        }
    }

    // BDS sends the effect's modifier itself: it is used as sent and never removed here.
    TEST(MovementSpeedEffect, KeepsTheModifierOfTheServer) {
        const auto& speed = kEffectSpeedModifiers[0];
        Modifier sent;
        sent.id = "91AEAA56-376B-4498-935B-2F7F68070635";
        sent.name = "MovementSpeed";
        sent.amount = 0.2f;
        sent.operation = 2;
        sent.operand = 2;
        sent.serializable = true;
        std::vector<Modifier> modifiers{sent};
        MovementSpeedEffect state;
        EXPECT_FALSE(state.Sync(modifiers, speed, 1))
            << "a server-sent modifier is not duplicated, whatever the case of its id";
        EXPECT_FALSE(state.owned);
        ASSERT_EQ(modifiers.size(), 1);
        EXPECT_FALSE(state.Sync(modifiers, speed, 2)) << "a server-sent modifier keeps the server's amount";
        EXPECT_NEAR(modifiers[0].amount, 0.2f, 1e-6f);
        EXPECT_FALSE(state.Sync(modifiers, speed, 0))
            << "a server-sent modifier is left for the server to remove";
        EXPECT_EQ(modifiers.size(), 1);
    }
}
