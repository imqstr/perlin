#pragma once
#include "plugin/PluginApi.hpp"
#include "world/level/chunk/Chunk.hpp"

#include <cstdint>
#include <random>
#include <string>
#include <vector>

namespace perlin::server {
    class ActorWorlds;
    class Dimensions;
    class PlayerList;
    struct ServerConfig;

    // The entities, items, blocks, biomes and features that mods add. They are simulated on vanilla
    // bases and announced to the client mods that draw them.
    class ContentRegistry {
    public:
        struct Biome {
            abi::ContentBiome def;
            int base = -1;
            std::vector<int> replaces;
            uint16_t surface = 0, filler = 0;
        };
        struct Feature {
            std::string owner;
            abi::ChunkFeature definition;
            std::vector<uint16_t> blocks;
            int width = 1, depth = 1;
        };

        ContentRegistry(const ServerConfig& config, const Dimensions& dimensions, const PlayerList& players,
                        ActorWorlds& actors);

        // The generator's number for a biome name, or -1.
        static int BiomeIndex(const std::string& name);

        const std::vector<abi::ContentEntry>& Entries() const {
            return entries;
        }
        const std::vector<Feature>& Features() const {
            return features;
        }
        const abi::ContentEntry* Find(const std::string& id) const;
        // False when another plugin has the id, or the same id is another kind of content.
        bool MayRegister(const std::string& kind, const std::string& id, const std::string& owner) const;
        // Replaces an entry of the same kind and id, and tells the client mods.
        void Register(abi::ContentEntry entry);
        void Put(abi::ContentEntity entity);
        void Put(Biome biome);
        void Put(Feature feature);
        bool Remove(const std::string& kind, const std::string& id);
        void Announce() const;

        // Biomes and features on a chunk that was just generated.
        void OnNewChunk(int dimension, ChunkPos pos, ChunkColumn& column) const;
        // Every ten seconds the entities' spawn rules try a group near each player.
        void TickSpawns();

    private:
        const ServerConfig& config;
        const Dimensions& dimensions;
        const PlayerList& players;
        ActorWorlds& actors;
        std::vector<abi::ContentEntry> entries;
        std::vector<abi::ContentEntity> entities;
        std::vector<Biome> biomes;
        std::vector<Feature> features;
        std::mt19937 rng{std::random_device{}()};
        int ticks = 0;
    };
}
