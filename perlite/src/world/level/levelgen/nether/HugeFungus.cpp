#include "world/level/levelgen/nether/NetherView.hpp"

#include <algorithm>
#include <cstdlib>

namespace perlin::server::nether {
    void GrowHugeFungus(View& v, bedrock::MersenneTwister& r, int x, int y, int z, bool warped) {
        const FeatureBlocks& id = v.blocks;
        const uint16_t nylium = warped ? id.warpedNylium : id.crimsonNylium;
        int height = 4 + r.NextInt(10);
        if (r.NextInt(12) == 0)
            height *= 2;
        if (y + height + 1 >= 127)
            return;
        while (y > 0) {
            const auto below = v.Get(x, y - 1, z), here = v.Get(x, y, z);
            if (below == id.lava || here == id.lava)
                return;
            if (below == nylium && v.Air(x, y, z))
                break;
            --y;
        }
        if (y <= 0)
            return;
        const bool thick = r.NextFloat() < 0.06f;
        const uint16_t stem = warped ? id.warpedStem : id.crimsonStem;
        const uint16_t hat = warped ? id.warpedWart : id.wartBlock;
        const auto replaceable = [&](int px, int py, int pz) {
            const auto block = v.Get(px, py, pz);
            return block == BlockRegistry::kAir || block == id.crimsonRoots || block == id.warpedRoots ||
                   block == id.sprouts || block == id.crimsonFungus || block == id.warpedFungus;
        };
        const int radius = thick ? 1 : 0;
        for (int dx = -radius; dx <= radius; ++dx)
            for (int dz = -radius; dz <= radius; ++dz) {
                const bool corner = thick && std::abs(dx) == radius && std::abs(dz) == radius;
                for (int h = 0; h < height; ++h)
                    if (replaceable(x + dx, y + h, z + dz) && (!corner || r.NextFloat() < 0.1f))
                        v.Set(x + dx, y + h, z + dz, stem);
            }
        // The height of the cap decides how wide its lower layers are.
        const int capHeight = std::min(r.NextInt(1 + height / 3) + 5, height);
        const int capTop = y + height, capBottom = capTop - capHeight;
        const auto vines = [&](int px, int py, int pz, int chance) {
            if (warped || r.NextInt(chance) != 0 || !v.Air(px, py - 1, pz))
                return;
            int len = r.NextInt(5);
            if (r.NextInt(6) == 0)
                len *= 2;
            if (r.NextInt(5) == 0)
                len = 1;
            for (int i = 0; i < len && v.Air(px, py - 1 - i, pz); ++i)
                v.Set(px, py - 1 - i, pz, id.weepingVines);
        };
        for (int py = capBottom; py <= capTop; ++py) {
            int capRadius = py < capTop - r.NextInt(3) ? 2 : 1;
            if (capHeight >= 9 && py < capBottom + 4)
                capRadius = 3;
            if (thick)
                ++capRadius;
            for (int dx = -capRadius; dx <= capRadius; ++dx)
                for (int dz = -capRadius; dz <= capRadius; ++dz) {
                    const int px = x + dx, pz = z + dz;
                    if (!replaceable(px, py, pz))
                        continue;
                    const bool edgeX = std::abs(dx) == capRadius, edgeZ = std::abs(dz) == capRadius;
                    const bool inner = !edgeX && !edgeZ && py != capTop;
                    if (py < capBottom + 3) {
                        if (inner)
                            continue;
                        if (v.Get(px, py - 1, pz) == hat)
                            v.Set(px, py, pz, hat);
                        else if (r.NextFloat() < 0.15f) {
                            v.Set(px, py, pz, hat);
                            vines(px, py, pz, 11);
                        }
                        continue;
                    }
                    if (inner) {
                        if (r.NextFloat() < 0.1f)
                            v.Set(px, py, pz, id.shroomlight);
                        else if (r.NextFloat() < 0.2f) {
                            v.Set(px, py, pz, hat);
                            vines(px, py, pz, 10);
                        }
                    } else {
                        const bool corner = edgeX && edgeZ;
                        if (r.NextFloat() < (corner ? 0.7f : 0.98f)) {
                            v.Set(px, py, pz, hat);
                            vines(px, py, pz, corner ? 12 : 14);
                        } else if (r.NextFloat() < 0.02f)
                            v.Set(px, py, pz, id.shroomlight);
                    }
                }
        }
    }
}
