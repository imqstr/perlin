#include "world/level/levelgen/feature/Features.hpp"

#include <algorithm>
#include <string>

namespace perlin::server::bedrock {
    namespace {
        int WaterDepth(const RegionView& view, const IVec3& p) {
            int depth = 0;
            while (view.Water(p.Up(depth))) {
                ++depth;
            }
            return depth;
        }
    }

    SedimentDisk::SedimentDisk(std::string_view name, int largest, int blocksDeep)
        : block(Blocks::Get().Id(name)), maxRadius(largest), depth(blocksDeep), keepsGrass(name == "clay") {}

    void SedimentDisk::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        static const BlockKinds grass{"grass_block"};
        if (!view.Water(p)) {
            return;
        }
        const int radius = 2 + random.NextInt(maxRadius - 2);
        for (int dx = -radius; dx <= radius; ++dx) {
            for (int dz = -radius; dz <= radius; ++dz) {
                if (dx * dx + dz * dz > radius * radius) {
                    continue;
                }
                for (int dy = -depth; dy <= depth; ++dy) {
                    const IVec3 q = p + IVec3{dx, dy, dz};
                    const BlockId old = view.Get(q);
                    if (view.blocks.Is(old, Tag::Dirt) || (!keepsGrass && grass.Contains(old))) {
                        view.Set(q, block);
                    }
                }
            }
        }
    }

    Kelp::Kelp() {
        const Blocks& all = Blocks::Get();
        const BlockId kelp = all.Id("kelp");
        for (size_t age = 0; age < byAge.size(); ++age) {
            byAge[age] = all.Flooded(all.With(kelp, "kelp_age", static_cast<int32_t>(age)));
        }
    }

    void Kelp::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        const IVec3 q{p.x, view.Surface(p.x, p.z), p.z};
        if (!view.Water(q) || !CanSurvive(view, byAge[0], q)) {
            return;
        }
        const int depth = WaterDepth(view, q);
        if (depth < 4) {
            return;
        }
        const int length = std::min(depth - 1, 3 + random.NextInt(depth - 3));
        random.Skip(4);
        for (int i = 0; i < length; ++i) {
            view.Set(q.Up(i), byAge[static_cast<size_t>(std::clamp(25 - length + i, 0, 25))]);
        }
    }

    Seagrass::Seagrass() {
        const auto shape = [](const char* type) {
            const Blocks& all = Blocks::Get();
            return all.Flooded(all.With(all.Id("seagrass"), "sea_grass_type", std::string(type)));
        };
        single = shape("default");
        lower = shape("double_bot");
        upper = shape("double_top");
    }

    void Seagrass::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        static const BlockKinds plants{"kelp", "seagrass"};
        const IVec3 q{p.x, view.Surface(p.x, p.z), p.z};
        if (!view.Water(q) || !CanSurvive(view, single, q)) {
            // A taken column uses fewer random words than a new plant, and bare ground none.
            if (plants.Contains(view.Get(q))) {
                random.Skip(4);
            }
            return;
        }
        const bool tall = random.NextFloat() < 0.3 && view.Water(q.Up());
        random.Skip(4);
        view.Set(q, tall ? lower : single);
        if (tall) {
            view.Set(q.Up(), upper);
        }
    }

    SeaPickles::SeaPickles() {
        const Blocks& all = Blocks::Get();
        for (size_t extra = 0; extra < clusters.size(); ++extra) {
            clusters[extra] =
                all.Flooded(all.With(all.Id("sea_pickle"), "cluster_count", static_cast<int32_t>(extra)));
        }
    }

    void SeaPickles::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        const IVec3 q{p.x, view.Surface(p.x, p.z), p.z};
        if (view.Water(q) && CanSurvive(view, clusters[0], q)) {
            view.Set(q, clusters[static_cast<size_t>(random.NextInt(4))]);
        }
    }
}
