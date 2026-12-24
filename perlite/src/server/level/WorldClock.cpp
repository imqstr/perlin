#include "server/level/WorldClock.hpp"

#include "network/session/Session.hpp"
#include "server/player/PlayerList.hpp"

namespace perlin::server {
    void WorldClock::SetDayTime(int64_t ticks, const PlayerList& players) {
        dayTime = std::max<int64_t>(0, ticks);
        for (Session* s : players.InGame())
            s->SendTime(WireTime());
    }
}
