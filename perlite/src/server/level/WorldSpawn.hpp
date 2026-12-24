#pragma once
#include "world/level/chunk/Chunk.hpp"

namespace perlin::server {
    class Dimensions;
    class PlayerList;

    // Where players start.
    class WorldSpawn {
    public:
        WorldSpawn(Dimensions& dimensions, const PlayerList& players)
            : dimensions(dimensions), players(players) {}

        int x = 0, y = 0, z = 0;
        // The height comes from the terrain noise until the chunk is there.
        bool unsettled = false;

        ChunkPos Chunk() const {
            return {x >> 4, z >> 4};
        }
        // Moves the spawn and tells the players.
        void Set(int x, int y, int z);
        // Puts the spawn of a new world on the ground of its chunk, and the players at it with it.
        // True when it moved.
        bool Settle();

    private:
        int TopOf(int x, int z) const;

        Dimensions& dimensions;
        const PlayerList& players;
    };
}
