#include "client/systems/attachable/AnimationStyle.hpp"
#include "client/systems/config/AntiAliasing.hpp"
#include "client/systems/config/Options.hpp"

#include <cstdio>
#include <cstdlib>

namespace {
    void Check(bool ok, const char* reason) {
        if (!ok) {
            std::fprintf(stderr, "%s\n", reason);
            std::exit(1);
        }
    }
}

int main() {
    using namespace perlin;
    const Options defaults;
    Check(!defaults.damageTint, "Full-screen damage tint must be opt-in");
    Check(defaults.entityDamageTint, "Entity hurt tint must remain enabled by default");
    Check(!defaults.bedrockAnimations, "Bedrock animations must be opt-in");
    Check(defaults.lightingStyle == "java", "Java lighting must be the default");
    Check(defaults.antiAliasing == 0, "Anti-aliasing must be off by default");
    for (bool bedrockAnimations : {false, true}) {
        const bool expected = !bedrockAnimations;
        for (int first : {0, 1, 2}) {
            for (int third : {0, 1, 2}) {
                anim::gFirstPersonStyle.store(first);
                anim::gThirdPersonStyle.store(third);
                Check(anim::ClassicFirstPerson(bedrockAnimations) == (first == 0 ? expected : first == 1),
                      "Incorrect first-person animation style or plugin priority");
                Check(anim::ClassicThirdPerson(bedrockAnimations) == (third == 0 ? expected : third == 1),
                      "Incorrect third-person animation style or plugin priority");
            }
        }
    }
    anim::gFirstPersonStyle.store(0);
    anim::gThirdPersonStyle.store(0);
    Check(antialiasing::FromStored(-1, false) == 0, "Missing AA setting should default to off");
    Check(antialiasing::FromStored(-1, true) == 4, "Legacy RGSS migration changed");
    for (int level : antialiasing::kLevels) {
        Check(antialiasing::FromStored(level, false) == level, "Explicit AA level lost");
        Check(antialiasing::FromStored(level, true) == level, "Legacy RGSS overrode explicit AA");
        Check(antialiasing::FromSlider(antialiasing::ToSlider(level)) == level, "AA slider mismatch");
    }
    std::puts("visual_defaults_selftest passed");
}
