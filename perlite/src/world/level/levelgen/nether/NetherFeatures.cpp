#include "world/level/levelgen/nether/NetherFeatures.hpp"

#include "world/level/block/BlockCatalog.hpp"
#include "world/level/levelgen/nether/NetherView.hpp"

namespace perlin::server::nether {
    const FeatureBlocks& FeatureBlocks::Get() {
        static const FeatureBlocks blocks = [] {
            const auto block = [](const char* name) {
                return BlockCatalog::Instance().DefaultBlock(name);
            };
            FeatureBlocks b;
            b.netherrack = block("minecraft:netherrack");
            b.glowstone = block("minecraft:glowstone");
            b.fire = block("minecraft:fire");
            b.soulFire = block("minecraft:soul_fire");
            b.quartz = block("minecraft:quartz_ore");
            b.gold = block("minecraft:nether_gold_ore");
            b.magma = block("minecraft:magma");
            b.debris = block("minecraft:ancient_debris");
            b.gravel = block("minecraft:gravel");
            b.blackstone = block("minecraft:blackstone");
            b.soulSand = block("minecraft:soul_sand");
            b.soulSoil = block("minecraft:soul_soil");
            b.lava = block("minecraft:lava");
            b.brownMushroom = block("minecraft:brown_mushroom");
            b.redMushroom = block("minecraft:red_mushroom");
            b.crimsonNylium = block("minecraft:crimson_nylium");
            b.warpedNylium = block("minecraft:warped_nylium");
            b.crimsonStem = block("minecraft:crimson_stem");
            b.warpedStem = block("minecraft:warped_stem");
            b.wartBlock = block("minecraft:nether_wart_block");
            b.warpedWart = block("minecraft:warped_wart_block");
            b.shroomlight = block("minecraft:shroomlight");
            b.crimsonRoots = block("minecraft:crimson_roots");
            b.warpedRoots = block("minecraft:warped_roots");
            b.sprouts = block("minecraft:nether_sprouts");
            b.crimsonFungus = block("minecraft:crimson_fungus");
            b.warpedFungus = block("minecraft:warped_fungus");
            b.weepingVines = block("minecraft:weeping_vines");
            b.twistingVines = block("minecraft:twisting_vines");
            b.basalt = block("minecraft:basalt");
            b.bedrock = block("minecraft:bedrock");
            return b;
        }();
        return blocks;
    }

    void DecorateNether(int64_t seed, int chunkX, int chunkZ, const ChunkColumn* const region[],
                        ChunkCache<SourceBlocks>& sources, ChunkColumn& out) {
        View view{chunkX, chunkZ, region, out};
        PlaceScattered(view, seed, sources);
        PlaceAncientDebris(view, seed);
        PlaceFungiAndBasalt(view, seed);
        PlaceSmallPlants(view, seed);
        PlaceSoulSand(view, seed);
    }
}
