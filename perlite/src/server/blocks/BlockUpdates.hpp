#pragma once
#include "world/level/BlockPos.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <unordered_map>

namespace perlin {
    class ThreadPool;
}

namespace perlin::server {
    class Containers;
    class Dimensions;
    class PlayerList;
    class Session;

    // The block changes of a tick, sent to the players at its end.
    class BlockUpdates {
    public:
        BlockUpdates(const PlayerList& players, const Dimensions& dimensions, ThreadPool& workers);

        void Add(const BlockPos& at, uint16_t block, int layer = 0);
        void Send(const Containers& containers);

    private:
        struct Chunk {
            std::map<std::array<int, 4>, uint16_t> changes; // x y z layer -> block
        };
        struct ChunkKey {
            int dimension;
            ChunkPos pos;
            bool operator==(const ChunkKey&) const = default;
        };
        struct ChunkKeyHash {
            size_t operator()(const ChunkKey& key) const {
                return ChunkPosHash{}(key.pos) + static_cast<size_t>(key.dimension);
            }
        };
        void SendBlockActor(Session& to, const BlockPos& at, uint16_t block,
                            const Containers& containers) const;

        const PlayerList& players;
        const Dimensions& dimensions;
        ThreadPool& workers;
        std::unordered_map<ChunkKey, Chunk, ChunkKeyHash> chunks;
    };
}
