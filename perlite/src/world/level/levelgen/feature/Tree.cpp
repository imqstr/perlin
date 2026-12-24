#include "world/level/levelgen/feature/Features.hpp"

#include <algorithm>
#include <string>

namespace perlin::server::bedrock {
    namespace {
        BlockId WoodBlock(std::string_view wood, std::string_view part) {
            return Blocks::Get().Id("minecraft:" + std::string(wood) + std::string(part));
        }
    }

    Tree::Tree(std::string_view wood, int shortest, int tallest, bool isConifer)
        : minHeight(shortest), maxHeight(tallest), conifer(isConifer), log(WoodBlock(wood, "_log")),
          leaves(WoodBlock(wood, "_leaves")), grass(Blocks::Get().Id("grass_block")),
          dirt(Blocks::Get().Id("dirt")),
          soil({"grass_block", "dirt", "podzol", "coarse_dirt", "moss_block"}),
          replaceable({"air", "short_grass", "fern", "snow_layer", std::string(wood) + "_leaves"}) {}

    void Tree::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        const int height = minHeight + random.NextInt(maxHeight - minHeight);
        const IVec3 ground = p.Down();
        if (!soil.Contains(view.Get(ground)) || p.y + height + 1 >= kMinY + kHeight) {
            return;
        }
        for (int y = 0; y < height; ++y) {
            if (!replaceable.Contains(view.Get(p.Up(y)))) {
                return;
            }
        }
        if (view.blocks.SameKind(view.Get(ground), grass)) {
            view.Set(ground, dirt);
        }
        for (int y = 0; y < height; ++y) {
            view.Set(p.Up(y), log);
        }
        for (int y = conifer ? std::max(2, height / 3) : height - 3; y <= height; ++y) {
            const int radius = conifer ? std::min(3, (height - y + 1) / 2) : y >= height - 1 ? 1 : 2;
            for (int dx = -radius; dx <= radius; ++dx) {
                for (int dz = -radius; dz <= radius; ++dz) {
                    const bool corner = std::abs(dx) == radius && std::abs(dz) == radius;
                    if (corner && (y == height || random.NextBoolean())) {
                        continue;
                    }
                    const IVec3 q = p + IVec3{dx, y, dz};
                    if (replaceable.Contains(view.Get(q))) {
                        view.Set(q, leaves);
                    }
                }
            }
        }
    }
}
