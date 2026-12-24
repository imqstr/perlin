#pragma once
#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/Generator.hpp"
#include "world/level/levelgen/bedrock/Random.hpp"

#include <bitset>
#include <cstdint>
#include <cstdlib>
#include <unordered_map>

namespace perlin::server::nether {
    // Network ids of the Nether's biomes.
    constexpr uint8_t kWastesId = 8, kSoulSandValleyId = 178, kCrimsonForestId = 179, kWarpedForestId = 180,
                      kBasaltDeltasId = 181;

    struct FeatureBlocks {
        uint16_t netherrack, glowstone, fire, soulFire, quartz, gold, magma, debris, gravel, blackstone,
            soulSand, soulSoil, lava, brownMushroom, redMushroom, crimsonNylium, warpedNylium, crimsonStem,
            warpedStem, wartBlock, warpedWart, shroomlight, crimsonRoots, warpedRoots, sprouts, crimsonFungus,
            warpedFungus, weepingVines, twistingVines, basalt, bedrock;
        static const FeatureBlocks& Get();
    };

    // The chunk being decorated, as it is written, inside its undecorated neighbours.
    struct View {
        int chunkX, chunkZ;
        const ChunkColumn* const* region;
        ChunkColumn& out;
        const FeatureBlocks& blocks = FeatureBlocks::Get();

        const ChunkColumn* Raw(int cx, int cz) const {
            const int dx = cx - chunkX, dz = cz - chunkZ;
            return std::abs(dx) <= kDecorationReach && std::abs(dz) <= kDecorationReach
                       ? region[DecorationSlot(dx, dz)]
                       : nullptr;
        }
        uint16_t Get(int x, int y, int z) const {
            if (y < 0 || y > 127) {
                return blocks.bedrock;
            }
            const int cx = x >> 4, cz = z >> 4;
            const ChunkColumn* column = cx == chunkX && cz == chunkZ ? &out : Raw(cx, cz);
            return column ? column->Get(x & 15, y, z & 15) : blocks.netherrack;
        }
        void Set(int x, int y, int z, uint16_t block) {
            if ((x >> 4) == chunkX && (z >> 4) == chunkZ && y > 0 && y < 127) {
                out.Set(x & 15, y, z & 15, block);
            }
        }
        bool Air(int x, int y, int z) const {
            return Get(x, y, z) == BlockRegistry::kAir;
        }
        // The same at every height; 0 outside the region.
        uint8_t BiomeAt(int x, int z) const {
            const ChunkColumn* column = Raw(x >> 4, z >> 4);
            return column ? column->NetBiome(x & 15, z & 15) : 0;
        }
        bool HasBiome(int cx, int cz, uint8_t biome) const {
            for (int x = 0; x < 16; x += 4) {
                for (int z = 0; z < 16; z += 4) {
                    if (BiomeAt(cx * 16 + x, cz * 16 + z) == biome) {
                        return true;
                    }
                }
            }
            return false;
        }
    };

    // What one source chunk places over undecorated terrain, so that every destination replays the same.
    class SourceView {
    public:
        const FeatureBlocks& blocks;
        explicit SourceView(View& destination) : blocks(destination.blocks), view(destination) {}
        uint16_t Get(int x, int y, int z) const {
            if (y < 0 || y >= 128) {
                return blocks.bedrock;
            }
            const ChunkColumn* column = view.Raw(x >> 4, z >> 4);
            if (!column) {
                return blocks.netherrack;
            }
            if (changedColumns.test(Column(x, z))) {
                if (const auto it = changes.find(Key(x, y, z)); it != changes.end()) {
                    return it->second;
                }
            }
            return column->Get(x & 15, y, z & 15);
        }
        bool Air(int x, int y, int z) const {
            return Get(x, y, z) == BlockRegistry::kAir;
        }
        void Set(int x, int y, int z, uint16_t block) {
            if (y <= 0 || y >= 127 || !view.Raw(x >> 4, z >> 4)) {
                return;
            }
            const uint16_t old = Get(x, y, z);
            if (old == block) {
                return;
            }
            changes[Key(x, y, z)] = block;
            changedColumns.set(Column(x, z));
            // Structures and the features of other source chunks stay.
            if (view.Get(x, y, z) == old) {
                view.Set(x, y, z, block);
            }
        }

    private:
        static constexpr int kSide = kDecorationSide * 16;
        size_t Column(int x, int z) const {
            constexpr int reach = kDecorationReach * 16;
            return static_cast<size_t>((x - view.chunkX * 16 + reach) * kSide +
                                       (z - view.chunkZ * 16 + reach));
        }
        uint32_t Key(int x, int y, int z) const {
            return static_cast<uint32_t>(Column(x, z)) * 128 + static_cast<uint32_t>(y);
        }
        View& view;
        std::unordered_map<uint32_t, uint16_t> changes;
        std::bitset<static_cast<size_t>(kSide* kSide)> changedColumns;
    };

    // Each replays its sources around the chunk; called in this order.
    void PlaceScattered(View& view, int64_t seed);
    void PlaceAncientDebris(View& view, int64_t seed);
    void PlaceFungiAndBasalt(View& view, int64_t seed);
    void PlaceSmallPlants(View& view, int64_t seed);
    void PlaceSoulSand(View& view, int64_t seed);

    void GrowHugeFungus(View& view, bedrock::MersenneTwister& random, int x, int y, int z, bool warped);
}
