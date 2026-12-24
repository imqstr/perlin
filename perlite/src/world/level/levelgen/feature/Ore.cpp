#include "world/level/levelgen/OreVein.hpp"
#include "world/level/levelgen/feature/Features.hpp"

#include <algorithm>
#include <string>

namespace perlin::server::bedrock {
    bool OreRequiresExposureCheck(MersenneTwister& random, double discardChance) {
        return discardChance > 0.0 && (discardChance >= 1.0 || random.NextFloat() < discardChance);
    }

    Ore::Ore(std::string_view name, int veinSize, float discardWhenExposed)
        : size(veinSize), discard(discardWhenExposed),
          stoneOre(Blocks::Get().Id("minecraft:" + std::string(name))),
          deepslateOre(Blocks::Get().Id("minecraft:deepslate_" + std::string(name))),
          stone({"stone", "granite", "diorite", "andesite"}), deepslate({"deepslate", "tuff"}) {}

    void Ore::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        const OreVein vein(random, p.x, p.y, p.z, size);
        std::vector<IVec3> tested;
        vein.ForEach([&](int x, int y, int z) {
            const IVec3 q{x, y, z};
            if (!RegionView::Contains(q)) {
                return;
            }
            const BlockId old = view.Get(q);
            const bool deep = deepslate.Contains(old);
            if (!deep && !stone.Contains(old)) {
                return;
            }
            // A block inside two spheres is tested once, also when its ore was discarded.
            if (discard > 0) {
                if (std::ranges::any_of(tested, [&](const IVec3& seen) {
                        return seen == q;
                    })) {
                    return;
                }
                tested.push_back(q);
            }
            if (OreRequiresExposureCheck(random, discard) &&
                std::ranges::any_of(kAllDirections, [&](Direction d) {
                    return view.Air(q + Offset(d));
                })) {
                return;
            }
            view.Set(q, deep ? deepslateOre : stoneOre);
        });
    }
}
