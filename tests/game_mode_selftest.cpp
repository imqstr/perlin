#include "client/systems/model/GameMode.hpp"

using namespace perlin::session;

constexpr bool matchesProtocol() {
    // Include unknown values on both sides of the documented wire range.
    for (int player = -2; player <= 9; ++player) {
        for (int world = -2; world <= 9; ++world) {
            const auto resolved =
                resolveGameMode(static_cast<GameMode>(player), static_cast<GameMode>(world));
            const int expected = player != 5 ? player : world == 5 ? 0 : world;
            if (static_cast<int>(resolved) != expected) {
                return false;
            }
            if (spectatorMode(resolved) != (expected == 3 || expected == 4 || expected == 6)) {
                return false;
            }
        }
    }
    return true;
}

static_assert(matchesProtocol());
int main() {}
