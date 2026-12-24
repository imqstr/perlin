#pragma once
#include <random>

namespace perlin::server {
    class ActorSurroundings;
    class ActorWorlds;
    class Equipment;
    class PlayerList;
    class Session;
    class Weather;
    struct ItemStack;
    struct WorldClock;

    namespace player {
        struct ItemUse;
    }

    // Bows, crossbows, tridents and everything that is thrown.
    class RangedUse {
    public:
        RangedUse(const WorldClock& clock, const Weather& weather, const PlayerList& players,
                  ActorWorlds& actors, ActorSurroundings& surroundings, Equipment& equipment);

        // Whether the item is drawn before it shoots.
        static bool Drawn(const ItemStack& item);
        bool CanDraw(Session& who) const;
        // A tick of drawing: a crossbow loads by itself.
        void Draw(Session& who, const player::ItemUse& use);
        void Release(Session& who, const player::ItemUse& use);
        // Throws the held item, or shoots with a loaded crossbow. False when the item does neither.
        bool Throw(Session& who);

    private:
        struct Aim {
            double x, y, z;
        };
        static Aim AimOf(const Session& who, float turn = 0.0f, float raise = 0.0f);
        void ReleaseBow(Session& who, int ticks);
        void LoadCrossbow(Session& who, const player::ItemUse& use, bool held);
        bool FireCrossbow(Session& who);
        void ReleaseTrident(Session& who, int ticks);

        const WorldClock& clock;
        const Weather& weather;
        const PlayerList& players;
        ActorWorlds& actors;
        ActorSurroundings& surroundings;
        Equipment& equipment;
        std::mt19937 rng{std::random_device{}()};
    };
}
