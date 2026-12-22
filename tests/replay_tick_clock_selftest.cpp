#include "client/systems/replay/ReplayTickClock.hpp"
#include "client/systems/replay/ReplayPose.hpp"
#include "util/SimClock.hpp"
#include <cstdio>
#include <cstdlib>
#include <vector>
using namespace perlin::replay;
#define CHECK(...)                                                                                           \
    do {                                                                                                     \
        if (!(__VA_ARGS__)) {                                                                                \
            std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #__VA_ARGS__);                              \
            std::exit(1);                                                                                    \
        }                                                                                                    \
    } while (0)
int main() {
    auto run = [](double frameMs) {
        ReplayTickClock clock;
        clock.Reset(0);
        double now = 0;
        unsigned packetCount = 0;
        std::vector<unsigned> observed;
        const std::vector<double> packets{0, 1, 49, 50, 51, 95, 100, 149, 150, 201, 202, 499, 500, 999, 1000};
        size_t next = 0;
        auto advance = [&](double at) {
            clock.AdvanceTo(
                at,
                [&](double d) {
                    now += d;
                },
                [&] {
                    CHECK(std::abs(now - 50.0 * (observed.size() + 1)) < 1e-7);
                    observed.push_back(packetCount);
                });
        };
        for (double target = frameMs;; target += frameMs) {
            target = std::min(target, 1000.0);
            while (next < packets.size() && packets[next] <= target) {
                advance(packets[next++]);
                ++packetCount;
            }
            advance(target);
            advance(target); // paused/repeated frames
            if (target == 1000.0)
                break;
        }
        CHECK(observed.size() == 20 && packetCount == packets.size());
        CHECK(clock.Partial() == 0.0);
        return observed;
    };
    auto reference = run(1000.0 / 30);
    CHECK(reference == run(1000.0 / 60));
    CHECK(reference == run(1000.0 / 144));
    CHECK(reference == run(1000.0 / 240));
    CHECK(reference == run(167));
    CHECK(reference == run(1000));
    ReplayTickClock clock;
    clock.Reset(1025);
    CHECK(clock.Partial() == 0.5);
    double elapsedMs = 0;
    int ticks = 0;
    const auto advance = [&](double deltaMs) {
        elapsedMs += deltaMs;
    };
    const auto tick = [&] {
        ++ticks;
    };
    clock.AdvanceTo(1000, advance, tick);
    CHECK(ticks == 0 && elapsedMs == 0 && clock.Partial() == 0.5);
    clock.AdvanceTo(1050, advance, tick);
    CHECK(ticks == 1 && elapsedMs == 25 && clock.Partial() == 0.0);
    Pose a{0, 64, 0, 179, 10, true}, b{4, 66, 0, -179, 20, true};
    for (int i = 0; i <= 12; ++i) {
        auto p = InterpolateReplayPose(a, 0, b, 50, 50.0 * i / 12);
        CHECK(std::abs(p.x - 4.0 * i / 12) < 1e-5);
        CHECK(std::abs(p.yaw - (179.0 + 2.0 * i / 12)) < 1e-4);
    }
    CHECK(InterpolateReplayPose(a, 0, b, 601, 300).x == a.x);
    b.x = 100;
    CHECK(InterpolateReplayPose(a, 0, b, 50, 25).x == a.x);
    CHECK(!perlin::SimClock::IsVirtual());
    perlin::SimClock::Advance(1000);
    CHECK(!perlin::SimClock::IsVirtual());
    perlin::SimClock::EnterVirtual();
    CHECK(perlin::SimClock::IsVirtual());
    auto start = perlin::SimClock::Now();
    CHECK(perlin::SimClock::Now() == start);
    perlin::SimClock::Advance(50);
    perlin::SimClock::Advance(-5);
    CHECK(std::chrono::duration_cast<std::chrono::milliseconds>(perlin::SimClock::Now() - start).count() ==
          50);
    perlin::SimClock::ExitVirtual();
    CHECK(!perlin::SimClock::IsVirtual());
    const auto real = std::chrono::steady_clock::now();
    CHECK(std::chrono::abs(perlin::SimClock::Now() - real) < std::chrono::seconds(1));
    std::puts(
        "replay tick clock: 30/60/144/240 FPS, irregular frames, pause, seek phase and pose interpolation passed");
}
