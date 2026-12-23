#include "client/features/worldview/ViewClock.hpp"

#include <cmath>
#include <cstdio>
#include <random>

namespace {
    int failures = 0;

    void check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }
}

int main() {
    using perlin::worldview::ViewClock;
    {
        ViewClock clock;
        check(clock.advance(0.025f) == 0, "half a tick runs nothing");
        check(std::abs(clock.partialTick() - 0.5f) < 1e-6f, "half a tick is carried");
        check(clock.advance(0.025f) == 1, "the second half completes the tick");
        check(clock.partialTick() < 1e-6f, "a completed tick leaves no remainder");
        check(clock.advance(0.1f) == 2, "a long frame runs every tick it covers");
    }
    {
        ViewClock clock;
        clock.advance(0.03f);
        const float before = clock.partialTick();
        check(clock.advance(0.0f) == 0 && clock.partialTick() == before, "no time changes nothing");
    }
    {
        ViewClock clock;
        std::minstd_rand random(1);
        std::uniform_real_distribution<float> frame(0.001f, 0.1f);
        double seconds = 0;
        int ticks = 0;
        bool inside = true;
        for (int i = 0; i < 100000; ++i) {
            const float dt = frame(random);
            seconds += dt;
            ticks += clock.advance(dt);
            inside &= clock.partialTick() >= 0.0f && clock.partialTick() <= 1.0f;
        }
        check(inside, "the partial tick stays between two ticks");
        check(std::abs(ticks + clock.partialTick() - seconds * 20.0) < 0.1,
              "the clock keeps 20 ticks a second");
    }
    std::puts(failures ? "view clock selftest FAILED" : "view clock selftest ok");
    return failures ? 1 : 0;
}
