#pragma once

namespace perlin::server::player {
    struct GameMode {
        enum : int { Survival = 0, Creative = 1, Adventure = 2, Spectator = 6 };

        int id = Survival;
        int flySpeed = 1; // the spectator's choice: 1, 2, 5, 10 or 20

        bool Is(int mode) const {
            return id == mode;
        }
        // Neither hurt nor hungry.
        bool Untouchable() const {
            return id == Creative || id == Spectator;
        }
    };
}
