#pragma once
#include "world/level/chunk/Chunk.hpp"

#include <random>
#include <string>
#include <vector>

namespace perlin::server {
    class ActorWorlds;
    class Connections;
    class Containers;
    class ContentRegistry;
    class Dimensions;
    class DragonFight;
    class LevelBlocks;
    class PluginEvents;
    class Redstone;
    class WorldSaver;
    class WorldSpawn;
    struct GeneratedExtra;
    struct ServerConfig;

    // The parts of the server that take in a chunk that was just loaded or generated.
    struct ArrivalParts {
        const ServerConfig& config;
        Dimensions& dimensions;
        LevelBlocks& blocks;
        Containers& containers;
        Connections& connections;
        Redstone& redstone;
        ActorWorlds& actors;
        DragonFight& fight;
        WorldSpawn& spawn;
        WorldSaver& saver;
        ContentRegistry& content;
        PluginEvents& events;
    };

    class ChunkArrivals {
    public:
        explicit ChunkArrivals(const ArrivalParts& parts) : parts(parts) {}

        void Tick();

        bool bonusChest = false; // still to be placed at the spawn of a new world

    private:
        void Arrive(int dimension, ChunkPos pos);
        void FinishGenerated(int dimension, ChunkPos pos);
        void PlaceBonusChest(ChunkPos pos, std::vector<GeneratedExtra>& extras);
        void FillChest(int dimension, const GeneratedExtra& chest);

        ArrivalParts parts;
        std::mt19937 rng{std::random_device{}()};
    };
}
