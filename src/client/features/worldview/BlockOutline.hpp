#pragma once

#include "client/systems/blocks/BlockOutlineShape.hpp"
#include "client/systems/blocks/BlockUse.hpp"
#include "client/systems/blocks/BlockEntities.hpp"
#include "client/systems/hud/HudState.hpp"
#include "client/systems/player/Interaction.hpp"
#include "client/systems/player/InteractionRules.hpp"
#include "world/level/block/BlockPalette.hpp"
#include "world/movement/LidWorld.hpp"

namespace perlin::worldview {
    inline bool AdventureOutline(const std::string& name, const ui::HudItem& held, bool mayMine) {
        if (blockuse::IsInteractive(name))
            return true;
        if (held.Empty())
            return false;
        return (mayMine && interaction::ListsDestroyableBlock(held.canDestroy, name)) ||
               interaction::ListsDestroyableBlock(held.canPlaceOn, name);
    }

    // Resolve the visible selection separately from the interaction ray. A placement
    // assist or a bucket can supply a hit even without a selectable block there.
    inline bool BedrockOutline(const AimHit& hit, const Level& level, const BlockPalette& palette,
                               const BlockLibrary* blocks, const BlockEntityStore* entities, glm::dvec3& lo,
                               glm::dvec3& hi) {
        if (hit.kind != AimHit::Kind::Block || hit.buildAssist)
            return false;
        const glm::ivec3 pos(hit.bx, hit.by, hit.bz);
        const auto id = level.GetBlock(pos.x, pos.y, pos.z);
        if (!id)
            return false;
        const auto name = palette.Name(id);
        const LevelCollision world(level, blocks);
        static thread_local std::vector<physics::Box> boxes;
        bool found = false;
        const auto include = [&](glm::ivec3 p) {
            if (!world.Selection(p.x, p.y, p.z, boxes))
                return;
            // Some state definitions carry a separate outline; the hit boxes
            // can be narrower or extend past the visual bounds.
            const bool open = physics::FindLid(level.ShulkerLids(), p.x, p.y, p.z) != nullptr;
            if (!open && !level.JavaProtocol() && name.starts_with("minecraft:") &&
                name != "minecraft:bamboo") {
                if (const auto* shape = BlockOutlineShape(level.GetBlock(p.x, p.y, p.z)))
                    boxes.assign(1, *shape);
            }
            for (const auto& box : boxes) {
                const auto a = glm::dvec3(p) + glm::dvec3(box.x0, box.y0, box.z0);
                const auto b = glm::dvec3(p) + glm::dvec3(box.x1, box.y1, box.z1);
                if (!glm::all(glm::lessThan(a, b)))
                    continue;
                lo = found ? glm::min(lo, a) : a;
                hi = found ? glm::max(hi, b) : b;
                found = true;
            }
        };
        include(pos);
        if (!found)
            return false;

        if (level.JavaProtocol() || !name.starts_with("minecraft:"))
            return true;
        if (entities && name.ends_with("chest") && name != "minecraft:ender_chest") {
            const auto dir = palette.StateString(id, "minecraft:cardinal_direction", "");
            const bool alongZ = dir.empty() ? palette.StateInt(id, "facing_direction", 3) >= 4
                                            : dir == "west" || dir == "east";
            BlockEntity chest;
            const bool paired = entities->Get(pos.x, pos.y, pos.z, chest) && chest.paired;
            // The partner's block entity can arrive before the one being aimed at.
            for (int step : {-1, 1}) {
                const auto p = pos + (alongZ ? glm::ivec3(0, 0, step) : glm::ivec3(step, 0, 0));
                if (level.GetBlock(p.x, p.y, p.z) != id)
                    continue;
                BlockEntity other;
                if (paired ? chest.pairX == p.x && chest.pairZ == p.z
                           : entities->Get(p.x, p.y, p.z, other) && other.paired && other.pairX == pos.x &&
                                 other.pairZ == pos.z) {
                    include(p);
                    break;
                }
            }
        } else if (name == "minecraft:bed" || name == "minecraft:straw_bed") {
            constexpr glm::ivec3 steps[] = {{0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0}};
            const auto direction = [&](uint16_t block) {
                if (name == "minecraft:bed")
                    return palette.StateInt(block, "direction", 0) & 3;
                const auto facing = palette.StateString(block, "minecraft:cardinal_direction", "south");
                return facing == "west" ? 1 : facing == "north" ? 2 : facing == "east" ? 3 : 0;
            };
            const int dir = direction(id);
            const int head = palette.StateInt(id, "head_piece_bit", 0);
            const auto other = pos + (head ? -steps[dir] : steps[dir]);
            const auto partner = level.GetBlock(other.x, other.y, other.z);
            if (partner && palette.Name(partner) == name && direction(partner) == dir &&
                palette.StateInt(partner, "head_piece_bit", -1) == 1 - head)
                include(other);
        } else if (name.ends_with("_door") || palette.BlockHasProperty(name, "upper_block_bit")) {
            const int upper = palette.StateInt(id, "upper_block_bit", -1);
            if (upper == 0 || upper == 1) {
                const int y = pos.y + (upper ? -1 : 1);
                const auto partner = level.GetBlock(pos.x, y, pos.z);
                if (partner && palette.Name(partner) == name &&
                    palette.StateInt(partner, "upper_block_bit", -1) == 1 - upper)
                    include({pos.x, y, pos.z});
            }
        }
        return true;
    }
}
