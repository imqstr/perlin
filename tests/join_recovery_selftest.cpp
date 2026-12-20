#ifdef NDEBUG
#undef NDEBUG
#endif
#include "client/systems/multiplayer/SessionPolicy.hpp"
#include <cassert>
#include <cstdio>
using namespace perlin::session;
int main() {
    constexpr auto failure = "\xc2\xa7"
                             "cError handling login";
    for (bool transfer : {false, true}) {
        assert(RecoverJoin(true, false, transfer, false, 0, failure, true, false) ==
               JoinRecovery::UncachedLogin);
        assert(RecoverJoin(true, false, transfer, true, -1, "timed out", false, false) ==
               JoinRecovery::Transport);
        for (auto msg :
             {"Please keep your CPS under 20", "Error handling login: banned", "Outdated client", ""})
            assert(RecoverJoin(true, false, transfer, false, 0, msg, true, false) == JoinRecovery::None);
        assert(RecoverJoin(true, false, transfer, false, 0, failure, false, false) == JoinRecovery::None);
        assert(RecoverJoin(true, false, transfer, false, 0, failure, true, true) == JoinRecovery::None);
        assert(RecoverJoin(true, false, transfer, false, 46, failure, true, false) == JoinRecovery::None);
        assert(RecoverJoin(false, false, transfer, true, -1, "", false, false) == JoinRecovery::None);
        assert(RecoverJoin(false, true, transfer, false, 0, failure, true, false) == JoinRecovery::None);
        assert(RecoverJoin(false, true, transfer, true, -1, "", false, false) ==
               (transfer ? JoinRecovery::None : JoinRecovery::Transport));
    }
    std::puts("join recovery policy passed");
}
