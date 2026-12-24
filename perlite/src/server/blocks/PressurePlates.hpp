#pragma once

namespace perlin::server {
    class ActorWorlds;
    class PlayerList;
    class Redstone;

    // Finds the plates that players, mobs and items stand on.
    class PressurePlates {
    public:
        PressurePlates(Redstone& redstone, const PlayerList& players, ActorWorlds& actors)
            : redstone(redstone), players(players), actors(actors) {}

        void Tick();

    private:
        void Touch(int dimension, double x, double y, double z, double width, bool living);

        Redstone& redstone;
        const PlayerList& players;
        ActorWorlds& actors;
    };
}
