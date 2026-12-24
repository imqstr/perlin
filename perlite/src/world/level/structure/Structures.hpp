#pragma once
#include "world/level/chunk/Chunk.hpp"
#include "world/level/levelgen/ChunkCache.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"
#include "world/level/structure/Blueprint.hpp"

#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace perlin::server::structure {
    using bedrock::LegacyRandom;

    // What the generator can say about the world without generating chunks.
    struct WorldProbe {
        int64_t seed = 0;
        int dimension = kOverworld;
        int minY = -64, maxY = 319;
        // One above the highest block of the terrain, water included.
        std::function<int(int x, int z)> surface;
        // One above the highest solid block.
        std::function<int(int x, int z)> ground;
        // The biome at a block, an index into kGeneratorBiomes.
        std::function<int(int x, int y, int z)> biome;

        bool BiomeIn(int x, int y, int z, std::initializer_list<std::string_view> names) const;
    };

    struct Piece {
        Piece(std::shared_ptr<const Blueprint> blueprint, int turns, int x, int y, int z,
              bool mirrorZ = false);

        std::shared_ptr<const Blueprint> blueprint;
        std::vector<uint16_t> blocks; // by state of the blueprint
        int turns;
        bool mirrorZ; // before the turns
        int x, y, z;  // where the blueprint's origin goes
        Box box;
        // Sandstone from this height down to solid ground, under the whole box.
        std::optional<int> sandstoneFrom;

        std::pair<int, int> WorldXZ(int localX, int localZ) const {
            const auto [dx, dz] = Turned(turns, localX, mirrorZ ? -localZ : localZ);
            return {x + dx, z + dz};
        }
    };

    // A structure as it starts in one chunk. A kind of structure adds its pieces, or none where it cannot be.
    struct Start {
        Start(const WorldProbe& world, int chunkX, int chunkZ);
        // Pieces that would leave the world are left out.
        void Add(Blueprint blueprint, int turns, int x, int y, int z);
        void Add(std::shared_ptr<const Blueprint> blueprint, int turns, int x, int y, int z,
                 bool mirrorZ = false);
        bool Clashes(const Box& box) const;
        // Whether the ground in the middle of the chunk has one of the biomes.
        bool CenterIn(std::initializer_list<std::string_view> biomes) const;
        int CenterX() const {
            return chunkX * 16 + 8;
        }
        int CenterZ() const {
            return chunkZ * 16 + 8;
        }

        const WorldProbe& world;
        int chunkX, chunkZ;
        LegacyRandom random;
        std::string_view type;
        bool levelsGround = false;
        std::vector<Piece> pieces;
        Box box;
    };

    struct StructureKind {
        std::string_view type;
        void (*build)(Start& start);
        bool levelsGround = false;
    };

    // The Nether's fortresses and bastions share one grid.
    struct NetherComplexCandidate {
        int chunkX, chunkZ;
        bool fortress;
    };
    NetherComplexCandidate NetherComplexInRegion(int64_t seed, int regionX, int regionZ);

    // The structures of one dimension: where they start, what they are made of, and writing them into the
    // chunks they reach. Several threads may use it at once.
    class StructureGenerator {
    public:
        explicit StructureGenerator(WorldProbe probe);

        // Writes what falls in the chunk.
        void Place(int chunkX, int chunkZ, ChunkColumn& out) const;
        // The start of a structure type nearest (x, z) within `radius` chunks.
        bool Locate(const std::string& type, int x, int z, int radius, int& outX, int& outZ) const;
        std::vector<std::shared_ptr<const Start>> StartsNear(int chunkX, int chunkZ) const;

        struct Set;

    private:
        using StartPtr = std::shared_ptr<const Start>;
        // The start of a set in a chunk its grid gives, or null where none of its kinds can be.
        StartPtr StartOf(size_t set, ChunkPos at) const;
        StartPtr Choose(const Set& set, ChunkPos at) const;
        StartPtr Build(const StructureKind& kind, ChunkPos at) const;

        WorldProbe probe;
        std::vector<const Set*> sets;
        std::vector<ChunkPos> strongholds;
        mutable ChunkCache<StartPtr> starts{16384};
    };

    // Small features placed inside one chunk, in this order from one random.
    void PlaceDungeon(LegacyRandom& random, const WorldProbe& probe, ChunkPos pos, ChunkColumn& out);
    void PlaceDesertWell(LegacyRandom& random, const WorldProbe& probe, ChunkPos pos, ChunkColumn& out);
    void PlaceGeode(LegacyRandom& random, const WorldProbe& probe, ChunkPos pos, ChunkColumn& out);
}
