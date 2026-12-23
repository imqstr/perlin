#include "client/features/worldview/ParticleTiles.hpp"

#include "client/systems/blocks/BlockCollision.hpp"
#include "client/systems/blocks/JavaGrass.hpp"
#include "client/systems/particle/TerrainTile.hpp"
#include "client/systems/renderer/LevelRenderer.hpp"
#include "world/level/block/BlockPalette.hpp"

namespace perlin::worldview {
    bool particleTile(const LevelRenderer& levelRenderer, const BlockPalette& palette, const Level* level,
                      bool bedrock, uint16_t id, glm::ivec3 pos, int face, particle::TileChoice& out) {
        const BlockAppearance& app = levelRenderer.Blocks().Look(id);
        const std::string name = palette.Name(id);
        const auto has = [&](const char* part) {
            return name.contains(part);
        };
        out.bedrock = bedrock;
        const auto pick = bedrock ? particle::BedrockTerrainTile(app, JavaGrassBlock(name))
                                  : particle::TerrainTileFor(app, face, has("grass_block"));
        if (bedrock && face >= 0 && level) {
            const LevelCollision world(*level, &levelRenderer.Blocks());
            std::vector<physics::Box> boxes;
            if (level->GetBlock(pos.x, pos.y, pos.z) == id && world.Selection(pos.x, pos.y, pos.z, boxes) &&
                !boxes.empty()) {
                out.lo = glm::dvec3(1);
                out.hi = glm::dvec3(0);
                for (const auto& box : boxes) {
                    out.lo = glm::min(out.lo, glm::dvec3(box.x0, box.y0, box.z0));
                    out.hi = glm::max(out.hi, glm::dvec3(box.x1, box.y1, box.z1));
                }
            }
        }
        if (!pick.tile)
            return false;
        const bool untinted =
            !pick.tintable || has("cherry_leaves") || has("azalea") || has("pale_oak_leaves");
        const bool foliageLike = !untinted && (has("leaves") || has("vine") || has("leaf_litter"));
        const bool grassLike = !untinted && (JavaGrassBlock(name) || JavaGrassPlant(name));
        out.tile = pick.tile;
        out.tint = (foliageLike || grassLike ||
                    (pick.tintable && app.overlayTile <= 0 && (app.tintSide || app.tintTop)))
                       ? glm::vec3(app.tintR, app.tintG, app.tintB)
                       : glm::vec3(1.0f);
        if ((foliageLike || grassLike) && out.tint == glm::vec3(0.0f))
            out.tint = glm::vec3(0.45f, 0.75f, 0.3f);
        const bool wantTint = foliageLike || grassLike || out.tint != glm::vec3(1.0f);
        if (wantTint && level && levelRenderer.Tints().Ready()) {
            const BiomeTints& tints = levelRenderer.Tints();
            const auto kind = JavaFoliageKind(name);
            if (kind == FoliageTintKind::Birch || kind == FoliageTintKind::Evergreen ||
                kind == FoliageTintKind::Untinted) {
                const auto c = tints.FoliageFor(kind, "minecraft:plains", bedrock);
                out.tint = {c[0], c[1], c[2]};
            } else if (kind == FoliageTintKind::Biome || kind == FoliageTintKind::Dry ||
                       (kind == FoliageTintKind::Other && (has("leaves") || has("vine")))) {
                const auto biomes = level->BiomeNeighborhood(pos.x, pos.y, pos.z);
                glm::vec3 sum(0.0f);
                for (int dz = -2; dz <= 2; dz++)
                    for (int dx = -2; dx <= 2; dx++) {
                        const auto c =
                            tints.FoliageFor(kind == FoliageTintKind::Dry ? kind : FoliageTintKind::Biome,
                                             tints.NameForId(biomes[(dz + 2) * 5 + dx + 2]), bedrock);
                        sum += glm::vec3(c[0], c[1], c[2]);
                    }
                out.tint = sum / 25.0f;
            } else if (JavaGrassBlock(name) || JavaGrassPlant(name)) {
                const auto biomes = level->BiomeNeighborhood(pos.x, pos.y, pos.z);
                glm::vec3 sum(0.0f);
                for (int dz = -2; dz <= 2; dz++)
                    for (int dx = -2; dx <= 2; dx++) {
                        const auto c = tints.Grass(tints.NameForId(biomes[(dz + 2) * 5 + dx + 2]), pos.x + dx,
                                                   pos.z + dz, bedrock);
                        sum += glm::vec3(c[0], c[1], c[2]);
                    }
                out.tint = sum / 25.0f;
            }
        }
        return true;
    }
}
