#include "client/systems/hand/HandAnim.hpp"

#include <cstdio>

using namespace perlin;

static int checks = 0, failures = 0;
#define CHECK(condition)                                                                                     \
    do {                                                                                                     \
        ++checks;                                                                                            \
        if (!(condition)) {                                                                                  \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #condition);                                \
            ++failures;                                                                                      \
        }                                                                                                    \
    } while (0)

static ui::HudItem Stack(const char* name, int count) {
    ui::HudItem item;
    item.name = name;
    item.count = count;
    return item;
}

int main() {
    CHECK(hand::SwingTicks(6, -1, -1) == 6);
    CHECK(hand::SwingTicks(6, 1, -1) == 4);
    CHECK(hand::SwingTicks(6, 0, 2) == 5);
    CHECK(hand::SwingTicks(6, -1, 0) == 8);
    CHECK(hand::SwingTicks(6, -1, 2) == 12);
    CHECK(hand::ModifiedSwingTicks(6, 5, -1) == 0);
    CHECK(hand::ModifiedSwingTicks(6, 7, 2) == -2);
    CHECK(hand::ModifiedSwingTicks(6, -1, 2) == 12);
    CHECK(hand::SwingTicks(6, 7, 2) == 1);

    {
        hand::Swing swing;
        swing.Start();
        CHECK(swing.Progress(0.5f) == 0.0f);
        const float expected[] = {0.0f, 1.0f / 6.0f, 2.0f / 6.0f, 3.0f / 6.0f, 4.0f / 6.0f, 5.0f / 6.0f};
        for (float e : expected) {
            swing.Tick(6);
            CHECK(swing.swinging && swing.anim == e);
        }
        CHECK(swing.Progress(1.0f) == 5.0f / 6.0f);
        swing.Tick(6);
        CHECK(!swing.swinging && swing.Progress(0.5f) == 5.0f / 6.0f + 0.5f / 6.0f);
        swing.Tick(6);
        CHECK(!swing.swinging && swing.Progress(0.5f) == 0.0f);
    }
    {

        hand::Swing swing;
        swing.Start();
        for (int i = 0; i < 2; i++)
            swing.Tick(6);
        swing.Start();
        CHECK(swing.time == 1);
        swing.Tick(6);
        swing.Tick(6);
        swing.Start();
        CHECK(swing.time == -1);
        swing.Tick(6);
        CHECK(swing.anim == 0.0f && swing.oAnim == 3.0f / 6.0f);

        CHECK(swing.Progress(0.5f) == 3.0f / 6.0f + 0.25f);
    }
    {
        hand::Swing swing;
        swing.Start();
        swing.Tick(0);
        CHECK(!swing.swinging && swing.anim == 0.0f);
    }
    {
        hand::Swing swing;
        swing.Start(false);
        for (int tick = 0; tick < 3; ++tick)
            swing.Tick(6);
        swing.Start(true);
        CHECK(!swing.offhand && swing.time == 2);
        swing.Tick(6);
        swing.Start(true);
        CHECK(swing.offhand && swing.time == -1);
        swing.Tick(6);
        swing.Start(false);
        CHECK(swing.offhand && swing.time == 0);
        for (int tick = 0; tick < 6; ++tick)
            swing.Tick(6);
        swing.Start(false);
        CHECK(!swing.offhand && swing.time == -1);
        swing.Tick(hand::ModifiedSwingTicks(6, 5, -1));
        CHECK(!swing.swinging && swing.Progress(0.5f) == 0.0f);
    }
    {
        hand::Swing swing;
        swing.Start(false);
        for (int tick = 0; tick < 3; ++tick)
            swing.Tick(5);
        swing.Start(true);
        CHECK(swing.offhand && swing.time == -1);
    }

    {
        hand::Swing swing;
        swing.Start();
        for (int tick = 0; tick < 5; ++tick)
            swing.Tick(6);
        // Changing to a longer duration mid-swing decreases the phase without wrapping.
        swing.Tick(12);
        CHECK(swing.Progress(1.0f) == swing.anim);
        CHECK(swing.Progress(0.75f) <= swing.oAnim && swing.Progress(0.75f) >= swing.anim);
    }
    {
        hand::Swing swing;
        swing.Start();
        for (int tick = 0; tick < 4; ++tick)
            swing.Tick(6);
        swing.Start(true);
        CHECK(swing.offhand && swing.Progress(0.5f) == 0.0f);
        swing.Tick(6);
        CHECK(swing.Progress(0.5f) == 0.0f);
        swing.Tick(6);
        CHECK(swing.Progress(0.5f) == 0.5f / 6.0f);
    }

    {

        ui::HudItem shown = Stack("minecraft:stone", 64);
        int slot = 0;
        float height = 1.0f;
        hand::TickEquip(shown, slot, height, Stack("minecraft:stone", 63), 0, true);
        CHECK(height == 1.0f && shown.count == 63);

        hand::TickEquip(shown, slot, height, ui::HudItem{}, 0, false);
        CHECK(height == 0.6f && shown.count == 63);
        hand::TickEquip(shown, slot, height, ui::HudItem{}, 0, false);
        hand::TickEquip(shown, slot, height, ui::HudItem{}, 0, false);
        CHECK(height == 0.0f && shown.Empty());
    }
    {

        ui::HudItem shown = Stack("minecraft:stone", 1);
        int slot = 0;
        float height = 1.0f;
        const ui::HudItem next = Stack("minecraft:stone", 64);
        hand::TickEquip(shown, slot, height, next, 1, true);
        CHECK(height == 0.6f && slot == 0);
        hand::TickEquip(shown, slot, height, next, 1, true);
        hand::TickEquip(shown, slot, height, next, 1, true);
        CHECK(height == 0.0f && slot == 1 && shown.count == 64);
        hand::TickEquip(shown, slot, height, next, 1, true);
        CHECK(height == 0.4f);
    }
    {

        ui::HudItem shown;
        int slot = 0;
        float height = 1.0f;
        hand::TickEquip(shown, slot, height, ui::HudItem{}, 3, true);
        CHECK(height == 1.0f);
    }

    std::printf("hand_anim_selftest: %d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
