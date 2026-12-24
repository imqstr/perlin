#include "client/systems/hand/HandAnim.hpp"

#include <gtest/gtest.h>

using namespace perlin;

namespace {

    ui::HudItem Stack(const char* name, int count) {
        ui::HudItem item;
        item.name = name;
        item.count = count;
        return item;
    }
}

TEST(HandAnim, SwingTicks) {
    EXPECT_EQ(hand::SwingTicks(6, -1, -1), 6);
    EXPECT_EQ(hand::SwingTicks(6, 1, -1), 4);
    EXPECT_EQ(hand::SwingTicks(6, 0, 2), 5);
    EXPECT_EQ(hand::SwingTicks(6, -1, 0), 8);
    EXPECT_EQ(hand::SwingTicks(6, -1, 2), 12);
    EXPECT_EQ(hand::ModifiedSwingTicks(6, 5, -1), 0);
    EXPECT_EQ(hand::ModifiedSwingTicks(6, 7, 2), -2);
    EXPECT_EQ(hand::ModifiedSwingTicks(6, -1, 2), 12);
    EXPECT_EQ(hand::SwingTicks(6, 7, 2), 1);
}

TEST(HandAnim, SwingAdvancesOncePerTick) {
    hand::Swing swing;
    swing.Start();
    EXPECT_EQ(swing.Progress(0.5f), 0.0f);
    const float expected[] = {0.0f, 1.0f / 6.0f, 2.0f / 6.0f, 3.0f / 6.0f, 4.0f / 6.0f, 5.0f / 6.0f};
    for (float e : expected) {
        swing.Tick(6);
        EXPECT_TRUE(swing.swinging);
        EXPECT_EQ(swing.anim, e);
    }
    EXPECT_EQ(swing.Progress(1.0f), 5.0f / 6.0f);
    swing.Tick(6);
    EXPECT_FALSE(swing.swinging);
    EXPECT_EQ(swing.Progress(0.5f), 5.0f / 6.0f + 0.5f / 6.0f);
    swing.Tick(6);
    EXPECT_FALSE(swing.swinging);
    EXPECT_EQ(swing.Progress(0.5f), 0.0f);
}

TEST(HandAnim, RestartingEarlyIsIgnored) {
    hand::Swing swing;
    swing.Start();
    for (int i = 0; i < 2; i++)
        swing.Tick(6);
    swing.Start();
    EXPECT_EQ(swing.time, 1);
    swing.Tick(6);
    swing.Tick(6);
    swing.Start();
    EXPECT_EQ(swing.time, -1);
    swing.Tick(6);
    EXPECT_EQ(swing.anim, 0.0f);
    EXPECT_EQ(swing.oAnim, 3.0f / 6.0f);

    EXPECT_EQ(swing.Progress(0.5f), 3.0f / 6.0f + 0.25f);
}

TEST(HandAnim, StopEndsTheSwing) {
    hand::Swing swing;
    swing.Start();
    swing.Tick(0);
    EXPECT_FALSE(swing.swinging);
    EXPECT_EQ(swing.anim, 0.0f);
}

TEST(HandAnim, OffhandSwingWaitsForTheMainHand) {
    hand::Swing swing;
    swing.Start(false);
    for (int tick = 0; tick < 3; ++tick)
        swing.Tick(6);
    swing.Start(true);
    EXPECT_FALSE(swing.offhand);
    EXPECT_EQ(swing.time, 2);
    swing.Tick(6);
    swing.Start(true);
    EXPECT_TRUE(swing.offhand);
    EXPECT_EQ(swing.time, -1);
    swing.Tick(6);
    swing.Start(false);
    EXPECT_TRUE(swing.offhand);
    EXPECT_EQ(swing.time, 0);
    for (int tick = 0; tick < 6; ++tick)
        swing.Tick(6);
    swing.Start(false);
    EXPECT_FALSE(swing.offhand);
    EXPECT_EQ(swing.time, -1);
    swing.Tick(hand::ModifiedSwingTicks(6, 5, -1));
    EXPECT_FALSE(swing.swinging);
    EXPECT_EQ(swing.Progress(0.5f), 0.0f);
}

TEST(HandAnim, OffhandSwingStartsAfterTheHalf) {
    hand::Swing swing;
    swing.Start(false);
    for (int tick = 0; tick < 3; ++tick)
        swing.Tick(5);
    swing.Start(true);
    EXPECT_TRUE(swing.offhand);
    EXPECT_EQ(swing.time, -1);
}

TEST(HandAnim, ProgressStaysAtItsPeakWhenTheSwingSlowsDown) {
    hand::Swing swing;
    swing.Start();
    for (int tick = 0; tick < 5; ++tick)
        swing.Tick(6);
    // Changing to a longer duration mid-swing decreases the phase without wrapping.
    swing.Tick(12);
    EXPECT_EQ(swing.Progress(1.0f), swing.anim);
    EXPECT_LE(swing.Progress(0.75f), swing.oAnim);
    EXPECT_GE(swing.Progress(0.75f), swing.anim);
}

TEST(HandAnim, RestartResetsTheProgress) {
    hand::Swing swing;
    swing.Start();
    for (int tick = 0; tick < 4; ++tick)
        swing.Tick(6);
    swing.Start(true);
    EXPECT_TRUE(swing.offhand);
    EXPECT_EQ(swing.Progress(0.5f), 0.0f);
    swing.Tick(6);
    EXPECT_EQ(swing.Progress(0.5f), 0.0f);
    swing.Tick(6);
    EXPECT_EQ(swing.Progress(0.5f), 0.5f / 6.0f);
}

TEST(HandAnim, EquipLowersTheEmptiedHand) {
    ui::HudItem shown = Stack("minecraft:stone", 64);
    int slot = 0;
    float height = 1.0f;
    hand::TickEquip(shown, slot, height, Stack("minecraft:stone", 63), 0, true);
    EXPECT_EQ(height, 1.0f);
    EXPECT_EQ(shown.count, 63);

    hand::TickEquip(shown, slot, height, ui::HudItem{}, 0, false);
    EXPECT_EQ(height, 0.6f);
    EXPECT_EQ(shown.count, 63);
    hand::TickEquip(shown, slot, height, ui::HudItem{}, 0, false);
    hand::TickEquip(shown, slot, height, ui::HudItem{}, 0, false);
    EXPECT_EQ(height, 0.0f);
    EXPECT_TRUE(shown.Empty());
}

TEST(HandAnim, EquipSwapsAtTheLowestPoint) {
    ui::HudItem shown = Stack("minecraft:stone", 1);
    int slot = 0;
    float height = 1.0f;
    const ui::HudItem next = Stack("minecraft:stone", 64);
    hand::TickEquip(shown, slot, height, next, 1, true);
    EXPECT_EQ(height, 0.6f);
    EXPECT_EQ(slot, 0);
    hand::TickEquip(shown, slot, height, next, 1, true);
    hand::TickEquip(shown, slot, height, next, 1, true);
    EXPECT_EQ(height, 0.0f);
    EXPECT_EQ(slot, 1);
    EXPECT_EQ(shown.count, 64);
    hand::TickEquip(shown, slot, height, next, 1, true);
    EXPECT_EQ(height, 0.4f);
}

TEST(HandAnim, EquipKeepsAnEmptyHandUp) {
    ui::HudItem shown;
    int slot = 0;
    float height = 1.0f;
    hand::TickEquip(shown, slot, height, ui::HudItem{}, 3, true);
    EXPECT_EQ(height, 1.0f);
}
