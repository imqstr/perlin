#include "world/level/levelgen/bedrock/Biomes.hpp"
#include "world/level/levelgen/bedrock/SpawnRules.hpp"
#include "world/level/block/VoxelShapes.hpp"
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
    std::printf("Native catalog: %zu spawn rules; %zu voxel shapes\n", rules.Size(),
                VoxelShapes::Instance().Count());
}
