#pragma once
#include "server/player/component/Effects.hpp"

namespace perlin::server {
    class PlayerDamage;
    class Session;
    struct WorldClock;

    // Gives players status effects and takes them away, and tells their client.
    class PlayerEffects {
    public:
        PlayerEffects(const WorldClock& clock, PlayerDamage& damage);

        // A stronger or a longer one of the same kind stays.
        void Add(Session& who, int id, int amplifier, int ticks, bool particles = true, bool ambient = false);
        bool Remove(Session& who, int id);
        void Clear(Session& who);

    private:
        enum class Change { Added = 1, Modified = 2, Removed = 3 };
        void Tell(Session& who, int id, const player::Effect& effect, Change change) const;

        const WorldClock& clock;
        PlayerDamage& damage;
    };
}
