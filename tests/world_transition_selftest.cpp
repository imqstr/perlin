#include "client/screen/screens/connection/WorldTransition.hpp"

#include <cstdio>

using perlin::screen::WorldTransition;
using namespace std::chrono_literals;

namespace {
    int failures = 0;
    void Check(bool ok, const char* what, int line) {
        if (!ok) {
            std::fprintf(stderr, "FAIL line %d: %s\n", line, what);
            ++failures;
        }
    }
#define CHECK(x) Check((x), #x, __LINE__)
}

int main() {
    const WorldTransition::TimePoint start{100s};

    // Without a move nothing is held, and an empty world is shown as soon as it is ready.
    WorldTransition transition;
    CHECK(!transition.Active());
    CHECK(!transition.HoldsPicture(start));
    CHECK(transition.MayShow(false, start));

    // The proxy's empty world is passed over; the real one is shown at once.
    transition.Begin(start);
    CHECK(transition.Active() && transition.HoldsPicture(start));
    CHECK(!transition.MayShow(false, start + 80ms));
    CHECK(transition.MayShow(true, start + 80ms));

    // The way back belongs to the same move and does not extend the wait.
    transition.Begin(start + 200ms);
    CHECK(transition.StartedAt() == start);
    CHECK(transition.HoldsPicture(start + WorldTransition::kHoldLimit - 1ms));
    CHECK(!transition.HoldsPicture(start + WorldTransition::kHoldLimit));

    // A slow move is still active behind the loading screen.
    CHECK(transition.Active());
    CHECK(!transition.MayShow(false, start + WorldTransition::kEmptyWorldLimit - 1ms));
    CHECK(transition.MayShow(false, start + WorldTransition::kEmptyWorldLimit));

    transition.End();
    CHECK(!transition.Active() && !transition.HoldsPicture(start + 210ms));
    transition.Begin(start + 5s);
    CHECK(transition.StartedAt() == start + 5s && transition.HoldsPicture(start + 5s));

    if (!failures)
        std::puts("world transition ok");
    return failures ? 1 : 0;
}
