#pragma once

namespace perlin::server {
    class GameRules;
    class PlayerList;
    class Weather;
    struct WorldClock;

    // Skips the night, and the storm, once enough players have slept for five seconds.
    class SleepCycle {
    public:
        SleepCycle(const GameRules& rules, const PlayerList& players, WorldClock& clock, Weather& weather);

        void Tick();

    private:
        const GameRules& rules;
        const PlayerList& players;
        WorldClock& clock;
        Weather& weather;
        int ticks = 0;
    };
}
