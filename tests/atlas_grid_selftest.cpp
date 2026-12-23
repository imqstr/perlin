#include "client/systems/gfx/AtlasGrid.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>
#include <tuple>

using namespace perlin;

namespace {
    int failures = 0;
    void Check(bool ok, const char* what) {
        if (!ok) {
            std::printf("FAIL %s\n", what);
            ++failures;
        }
    }

    int Texel(float coordinate, int size) {
        const float wrapped = coordinate - std::floor(coordinate);
        return std::min(static_cast<int>(wrapped * static_cast<float>(size)), size - 1);
    }
}

int main() {
    Check(AtlasGrid(2048) == 1 && AtlasGrid(4096) == 1, "a layer per tile where the device has enough");
    Check(AtlasGrid(1024) == 2 && AtlasGrid(512) == 2, "four tiles per layer from 512 layers");
    Check(AtlasGrid(256) == 4, "sixteen tiles per layer at the smallest guaranteed limit");
    for (const int limit : {1, 64, 256, 300, 512, 1000, 1024, 2047, 2048, 16384}) {
        const int grid = AtlasGrid(limit);
        std::set<std::tuple<uint32_t, uint32_t, uint32_t>> used;
        bool inside = true;
        for (int tile = 0; tile < kAtlasPageTiles; ++tile) {
            const AtlasCell cell = AtlasCellOf(tile, grid);
            inside &= cell.layer < static_cast<uint32_t>(limit) && cell.x < static_cast<uint32_t>(grid) &&
                      cell.y < static_cast<uint32_t>(grid);
            used.emplace(cell.layer, cell.x, cell.y);
        }
        Check(inside, "every tile of a page fits the device limit");
        Check(used.size() == static_cast<size_t>(kAtlasPageTiles), "no two tiles share a cell");
    }

    // The wrap in atlas_pages.slang reads the texel that a repeating sampler reads from a lone tile.
    std::mt19937 rng(91827);
    std::uniform_real_distribution<float> coordinate(-64.0f, 64.0f);
    for (int i = 0; i < 200000; ++i) {
        const int size = 16 << (rng() % 5), grid = 1 << (1 + rng() % 2);
        const int mip = static_cast<int>(rng() % static_cast<uint32_t>(std::log2(size) + 1));
        const float uv =
            i % 4 ? coordinate(rng)
                  : static_cast<float>(static_cast<int>(rng() % 4096) - 2048) / static_cast<float>(size);
        const int corner = static_cast<int>(rng() % static_cast<uint32_t>(grid));
        const float margin = 0.5f / static_cast<float>(size);
        const float inside = std::clamp(uv - std::floor(uv), margin, 1.0f - margin);
        const float packed = (static_cast<float>(corner) + inside) / static_cast<float>(grid);
        const int mipSize = size >> mip;
        const int texel = static_cast<int>(std::floor(packed * static_cast<float>(mipSize * grid)));
        if (texel != corner * mipSize + Texel(uv, mipSize)) {
            std::printf("uv %f size %d mip %d grid %d: %d\n", static_cast<double>(uv), size, mip, grid,
                        texel);
            Check(false, "the packed tile repeats like a lone one");
            break;
        }
    }
    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
