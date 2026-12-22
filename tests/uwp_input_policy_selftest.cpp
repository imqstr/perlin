#include "client/platform/sdl/UwpInputPolicy.hpp"
#include <cstdio>
#include <initializer_list>

int main() {
    using namespace perlin::uwp;
    int failures = 0;
    auto check = [&](bool pass, const char* message) {
        if (!pass) {
            std::fprintf(stderr, "%s\n", message);
            ++failures;
        }
    };
    for (bool requested : {false, true})
        for (bool active : {false, true})
            for (bool text : {false, true})
                for (bool touch : {false, true})
                    check(WantsRelative(requested, active, text, touch) ==
                              (requested && active && !text && !touch),
                          "relative policy mismatch");
    check(!LogicalCaptured(true, false, false, false, true), "failed mouse capture must stay uncaptured");
    check(LogicalCaptured(true, false, true, false, true), "gamepad independent of physical capture");
    check(LogicalCaptured(true, true, false, false, true), "mouse capture succeeds");
    check(!LogicalCaptured(true, true, true, true, false), "inactive app must release input");
    check(LogicalCaptured(false, false, false, true, true), "active touch mode remains captured");
    check(!LogicalCaptured(false, true, false, false, true), "explicit release clears capture");
    check(PixelCoordinate(640, 1280, 3840) == 1920, "4K horizontal mapping");
    check(PixelCoordinate(360, 720, 1440) == 720, "1440p vertical mapping");
    check(PixelCoordinate(10, 0, 2160) == 10, "invalid logical size");
    check(PointerSpeed(1, 2160) == 3 * PointerSpeed(1, 720), "controller speed scales by display extent");
    check(PointerSpeed(1, 720) == 980.0f, "reference controller speed");
    check(PointerSpeed(0.5f, 0) == 490.0f && PointerSpeed(0.5f, -1) == 490.0f,
          "invalid framebuffer height uses the reference height");
    if (!failures)
        std::puts("UWP capture, focus, coordinate and controller policy: passed");
    return failures != 0;
}
