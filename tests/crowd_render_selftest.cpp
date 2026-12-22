#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/entity/CrowdPose.hpp"
#include "client/systems/entity/NametagLayout.hpp"
#include <cassert>
#include <cstdio>

using namespace perlin::entity;

int main() {
    assert(!SamePoseSample(1, 36, 0, 0.001));
    assert(!SamePoseSample(1, 400, 1, 0));
    int builds = 0;
    for (int frame = 1; frame <= 600; ++frame) {
        int refresh = 0;
        for (int id = 1; id <= 100; ++id)
            refresh += !SamePoseSample(id, 400, (frame - 1) / 600.0, frame / 600.0);
        assert(refresh >= 12 && refresh <= 18);
        builds += refresh;
    }
    assert(builds == 9000);
    struct Actor {
        uint64_t spawnSerial = 1, flags = 0, flagsExtended = 0;
        uint32_t swingSerial = 0, hurtSerial = 0;
        float scale = 1;
        std::string mainHand, offHand, armor[4];
    } actor;
    CrowdPose pose;
    assert(!pose.Matches(actor, 0));
    assert(!pose.CanCacheBody(actor));
    pose.Capture(actor, 0);
    assert(pose.CanCacheBody(actor));
    for (auto& item : actor.armor) {
        item = "minecraft:diamond_chestplate";
        assert(!pose.CanCacheBody(actor));
        item = "minecraft:air";
        assert(pose.CanCacheBody(actor));
    }
    assert(pose.Matches(actor, 0));
    assert(!pose.Matches(actor, 1));
    actor.mainHand = "minecraft:bow";
    assert(!pose.Matches(actor, 0));
    pose.Capture(actor, 0);
    ++actor.swingSerial;
    assert(!pose.Matches(actor, 0));
    pose.Capture(actor, 0);
    ++actor.spawnSerial;
    assert(!pose.Matches(actor, 0));

    NametagLayout label;
    label.text = "Player";
    label.key = {1, 2, false, true, false};
    assert(label.Matches(label.key, "Player", ""));
    assert(!label.Matches(label.key, "Player", "badge"));
    assert(!label.Matches(label.key, "Updated", ""));
    assert(!label.Matches({1, 3, false, true, false}, "Player", ""));
    assert(!label.Matches({1, 2, false, true, true}, "Player", ""));
    assert(NametagLayout::TextOpacity(false, false, false) == 1.0f);
    assert(NametagLayout::TextOpacity(false, false, true) == 32.0f / 255.0f);
    assert(NametagLayout::TextOpacity(true, true, false) == 32.0f / 255.0f);
    assert(NametagLayout::TextOpacity(true, false, false) == 127.0f / 255.0f);
    std::printf("crowd_render_selftest passed (%d pose refreshes)\n", builds);
}
