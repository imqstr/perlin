#pragma once

namespace perlin::server {
    class GameRules;
    class PlayerList;
    class Session;
    class Weather;
    struct WorldClock;

    // Beds. Skips the night, and the storm, once enough players have slept for five seconds.
    class SleepCycle {
    public:
        SleepCycle(const GameRules& rules, const PlayerList& players, WorldClock& clock, Weather& weather);

        void Tick();
        // A used bed is also where the player comes back after death.
        void LieDown(Session& who, int x, int y, int z);
        void WakeUp(Session& who);

    private:
        const GameRules& rules;
        const PlayerList& players;
        WorldClock& clock;
        Weather& weather;
        int ticks = 0;
    };
}
