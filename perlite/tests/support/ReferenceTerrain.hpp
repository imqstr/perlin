#pragma once
#include "world/level/levelgen/bedrock/Overworld.hpp"
#include "world/level/levelgen/vanilla/VanillaDimension.hpp"

namespace perlin::server::test {
    inline std::unique_ptr<TerrainBackend> ReferenceBackend(const std::string& data, const std::string& pack,
                                                            uint64_t seed, int dimension, bool structures,
                                                            std::string& error) {
        ServerConfig config;
        config.seed = seed;
        config.generator = "bedrock";
        config.dataDir = data;
        config.vanillaPackResolved = true;
        config.resolvedVanillaPack = pack;
        config.structurePack = pack;
        config.generateStructures = structures;
        if (dimension == kOverworld)
            return bedrock::OverworldBackend::Create(config, error);
        return vanilla::VanillaDimensionBackend::Create(config, dimension, error);
    }

    inline ChunkColumn ReferenceColumn(TerrainBackend& backend, ChunkPos pos, bool decorate) {
        std::array<ChunkPos, kDecorationArea> positions;
        std::vector<ChunkColumn> columns(kDecorationArea);
        std::array<const ChunkColumn*, kDecorationArea> region;
        for (int dz = -kDecorationReach; dz <= kDecorationReach; ++dz)
            for (int dx = -kDecorationReach; dx <= kDecorationReach; ++dx) {
                const auto slot = DecorationSlot(dx, dz);
                positions[slot] = {pos.x + dx, pos.z + dz};
                region[slot] = &columns[slot];
            }
        backend.Generate(positions, columns);
        auto result = columns[DecorationSlot(0, 0)].Clone();
        if (decorate)
            backend.Decorate(pos, region.data(), result);
        return result;
    }
}
