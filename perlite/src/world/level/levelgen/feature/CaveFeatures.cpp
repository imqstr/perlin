#include "world/level/levelgen/feature/Features.hpp"

#include <string>

namespace perlin::server::bedrock {
    MossVegetation::MossVegetation()
        : moss(Blocks::Get().Id("moss_block")), carpet(Blocks::Get().Id("moss_carpet")),
          shortGrass(Blocks::Get().Id("short_grass")),
          tallGrassLower(Blocks::Get().IdWith("tall_grass", {{"upper_block_bit", false}})),
          tallGrassUpper(Blocks::Get().IdWith("tall_grass", {{"upper_block_bit", true}})),
          azalea(Blocks::Get().Id("azalea")), floweringAzalea(Blocks::Get().Id("flowering_azalea")) {}

    void MossVegetation::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        if (!view.Air(p) || !view.blocks.SameKind(view.Get(p.Down()), moss)) {
            return;
        }
        const int n = random.NextInt(20);
        if (n < 8) {
            view.Set(p, carpet);
        } else if (n < 15) {
            view.Set(p, shortGrass);
        } else if (n >= 17) {
            view.Set(p, n < 19 ? azalea : floweringAzalea);
        } else if (view.Air(p.Up())) {
            view.Set(p, tallGrassLower);
            view.Set(p.Up(), tallGrassUpper);
        }
    }

    PointedDripstone::PointedDripstone()
        : rock(Blocks::Get().Id("dripstone_block")), host({"stone", "deepslate", "tuff"}) {
        const Blocks& all = Blocks::Get();
        static constexpr const char* thickness[] = {"tip", "frustum", "base"};
        for (size_t hanging = 0; hanging < 2; ++hanging) {
            for (size_t part = 0; part < 3; ++part) {
                spikes[hanging][part] =
                    all.With(all.With(all.Id("pointed_dripstone"), "hanging", hanging == 1),
                             "dripstone_thickness", std::string(thickness[part]));
            }
        }
    }

    void PointedDripstone::Place(RegionView& view, const IVec3& p, MersenneTwister& random) const {
        const bool floor = view.Solid(p.Down()), ceiling = view.Solid(p.Up());
        if (!floor && !ceiling) {
            return;
        }
        const int wanted = 1 + random.NextInt(3);
        const int up = floor && (!ceiling || random.NextBoolean()) ? 1 : -1;
        const auto open = [&](const IVec3& q) {
            return RegionView::Contains(q) && (view.Air(q) || view.Water(q));
        };
        int length = 0;
        while (length < wanted && open(p.Up(up * length))) {
            ++length;
        }
        if (length == 0) {
            return;
        }
        if (host.Contains(view.Get(p.Down(up)))) {
            view.Set(p.Down(up), rock);
        }
        for (int i = 0; i < length; ++i) {
            view.Set(p.Up(up * i), spikes[up < 0][static_cast<size_t>(length - 1 - i)]);
        }
    }
}
