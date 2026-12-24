#include "client/systems/renderer/chunk/mesh/BlockMesher.hpp"
#include "client/systems/blocks/ScaffoldingModel.hpp"

namespace perlin::mesh_detail {
    // Each face has the light of the cell in front of it, without occlusion from the blocks around it.
    void BlockMesher::EmitScaffolding(BlockCtx& blk) {
        static constexpr int kNormals[6][3] = {{0, -1, 0}, {0, 1, 0},  {0, 0, -1},
                                               {0, 0, 1},  {-1, 0, 0}, {1, 0, 0}};
        static constexpr float kShades[6] = {kShadeBottom, kShadeTop, kShadeZ, kShadeZ, kShadeX, kShadeX};
        static constexpr int kClockwise[4] = {0, 3, 2, 1};
        const CellLight inside = OwnLight(blk.x, blk.y, blk.z, blk.id);
        for (const ModelQuad& quad : scaffolding::Model(blk.gi->hangingScaffolding)) {
            const int tile = scaffolding::TileOf(quad.tex, *blk.app);
            if (!tile)
                continue;
            CellLight cell = inside;
            if (quad.cull >= 0) {
                const int* normal = kNormals[quad.cull];
                const int x = blk.x + normal[0], y = blk.y + normal[1], z = blk.z + normal[2];
                if (cache.Occ(x, y, z))
                    continue;
                cell = OwnLight(x, y, z, cache.Get(x, y, z));
            }
            const bool under = quad.dir == 0 && UsesNetherLighting(terrainLighting);
            const float shade = under ? VerticalFaceShade(terrainLighting, false) : kShades[quad.dir];
            float u0, v0, u1, v1;
            BlockLibrary::TileUV(tile, u0, v0, u1, v1);
            float pos[4][3], color[4][3], uv[4][2], light[4][2], occlusion[4];
            for (int k = 0; k < 4; ++k) {
                const int i = kClockwise[k];
                pos[k][0] = blk.bx + quad.pos[i][0];
                pos[k][1] = blk.by + quad.pos[i][1];
                pos[k][2] = blk.bz + quad.pos[i][2];
                color[k][0] = color[k][1] = color[k][2] = shade;
                uv[k][0] = u0 + quad.uv[i][0] / 16.0f * (u1 - u0);
                uv[k][1] = v0 + quad.uv[i][1] / 16.0f * (v1 - v0);
                light[k][0] = cell.block;
                light[k][1] = cell.sky;
                occlusion[k] = 1.0f;
            }
            tess.SetLayer(RenderLayer::CutoutCull);
            tess.AddQuad(pos, color, uv, false, light, occlusion, shade);
        }
    }
}
