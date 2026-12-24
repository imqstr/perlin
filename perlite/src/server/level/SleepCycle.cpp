#include "server/level/SleepCycle.hpp"

#include "network/session/Session.hpp"
#include "server/level/GameRules.hpp"
#include "server/level/Weather.hpp"
#include "server/level/WorldClock.hpp"
#include "server/player/PlayerList.hpp"
#include "server/player/component/Sleeping.hpp"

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
            WakeUp(*s);
    }

    void SleepCycle::LieDown(Session& who, int x, int y, int z) {
        if (who.Sleeping() || who.Dead() || who.Spectator() || who.DimensionId() != kOverworld)
            return;
        const int64_t time = clock.TimeOfDay();
        if ((time < 12542 || time > 23459) && !weather.Thundering()) {
            who.SendActionBar("You can only sleep at night or during thunderstorms");
            who.SetSpawnPoint(x, y + 1, z);
            return;
        }
        const double dx = who.X() - (x + 0.5), dz = who.Z() - (z + 0.5);
        if (dx * dx + dz * dz > 9.0) {
            who.SendActionBar("You may not rest now; the bed is too far away");
            return;
        }
        who.Put(player::Sleeping{{who.DimensionId(), x, y, z}});
        who.SetSpawnPoint(x, y + 1, z);
        who.ShowLook();
        players.Say(who.Name() + " is sleeping in a bed");
    }

    void SleepCycle::WakeUp(Session& who) {
        if (!who.Sleeping())
            return;
        who.Drop<player::Sleeping>();
        who.ShowLook();
        proto::AnimatePacket wake;
        wake.actionId = proto::AnimatePacketActionId::WakeUp;
        wake.runtimeEntityId = who.Id();
        for (Session* s : players.In(who.DimensionId()))
            s->Send(wake);
    }
}
