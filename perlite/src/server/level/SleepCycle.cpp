#include "server/level/SleepCycle.hpp"

#include "network/session/Session.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/PlayerList.hpp"

#include <algorithm>

namespace perlin::server {
    SleepCycle::SleepCycle(const GameRules& rules, const PlayerList& players, WorldClock& clock,
                           Weather& weather)
        : rules(rules), players(players), clock(clock), weather(weather) {}

    void SleepCycle::Tick() {
        std::vector<Session*> sleepers;
        int counted = 0;
        for (Session* s : players.In(kOverworld)) {
            if (s->Spectator())
                continue;
            counted++;
            if (s->Sleeping())
                sleepers.push_back(s);
        }
        const int percent = std::clamp(rules.Value("playerssleepingpercentage"), 0, 100);
        const int needed = std::max(1, (counted * percent + 99) / 100);
        if (static_cast<int>(sleepers.size()) < needed) {
            ticks = 0;
            return;
        }
        if (++ticks < 100)
            return;
        ticks = 0;
        clock.SetDayTime((clock.dayTime / WorldClock::kDay + 1) * WorldClock::kDay, players);
        if (weather.Raining())
            weather.Set(Weather::Kind::Clear, 0);
        for (Session* s : sleepers)
            s->WakeUp();
    }
}
