#include "world/level/levelgen/bedrock/Biomes.hpp"
#include "world/level/levelgen/bedrock/SpawnRules.hpp"
#include "world/level/block/VoxelShapes.hpp"
#include "world/level/structure/CodeStructures.hpp"
#include <cstdio>
using namespace perlin::server;
int main() {
    bedrock::SpawnRules rules;
    if (rules.Size() < 12 || rules.Candidates(1).empty() || rules.Candidates(0).empty())
        return 3;
    bedrock::SpawnRules::Context ctx{1, 64, 15, 2, true, false, "minecraft:grass_block"};
    bool cow = false;
    for (auto id : rules.Candidates(1))
        if (rules.At(id).type == "minecraft:cow" && rules.At(id).Matches(ctx))
            cow = true;
    if (!cow)
        return 4;
    if (VoxelShapes::Instance().LoadBuiltin() < 10)
        return 6;
    structure::WorldProbe probe;
    probe.surface = [](int, int) {
        return 70;
    };
    probe.ground = probe.surface;
    for (const auto* name :
         {"village_plains", "village_desert", "village_savanna", "village_snowy", "village_taiga",
          "pillager_outpost", "bastion_remnant", "igloo", "shipwreck", "ocean_ruin", "ruined_portal",
          "ruined_portal_nether", "ancient_city", "trail_ruins", "nether_fossil"}) {
        bedrock::LegacyRandom random(42);
        structure::Start start;
        if (!structure::BuildNativeStructure(name, random, probe, 3, -2, start) || start.pieces.empty())
            return 7;
        for (const auto& piece : start.pieces)
            if (!piece.tmpl || piece.tmpl->blocks.empty() || piece.box.y0 < probe.minY ||
                piece.box.y1 > probe.maxY)
                return 8;
    }
    std::printf("Native catalog: %zu spawn rules; 15 native structure types; %zu voxel shapes\n",
                rules.Size(), VoxelShapes::Instance().Count());
}
