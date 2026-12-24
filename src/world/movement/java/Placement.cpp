#include "world/movement/java/Placement.hpp"

#include <algorithm>
#include <utility>

namespace perlin::physics::interact {
    namespace {
        constexpr Box fullCube{0, 0, 0, 1, 1, 1};
        const PlacementResult nothing{};
        const PlacementResult success{.succeeded = true};

        PlacementResult use(std::vector<PlacementResult::Change> changes, bool sounds = false) {
            return {.succeeded = true, .usesItem = true, .sounds = sounds, .changes = std::move(changes)};
        }

        bool overlaps(const Box& a, const Box& b) {
            return a.x1 > b.x0 && a.x0 < b.x1 && a.y1 > b.y0 && a.y0 < b.y1 && a.z1 > b.z0 && a.z0 < b.z1;
        }

        // One right click with an item on a block.
        struct Click {
            const InteractionRules& rules;
            const PlacementWorld& world;
            const HeldStack& held;
            const BlockClick& click;
            Cell at = click.at;
            int face = click.face;
            Cell beside = at.Beside(face);
            uint16_t clicked = world.state(at);
            const BlockRules& block = rules.block(BlockId(clicked));

            // The clicked cell when a block can take its place, or the one in front of its face.
            Cell target() const {
                return rules.Replaceable(clicked, world.state({at.x, at.y - 1, at.z})) ? at : beside;
            }

            bool mayEdit(Cell cell, int side) const {
                return world.mayEditOn(cell.Beside(side ^ 1));
            }

            bool materialReplaceable(Cell cell) const {
                return rules.block(BlockId(world.state(cell))).replaceable;
            }

            bool canStay(int id, Cell cell, int side) const {
                const auto state = [&](int x, int y, int z) {
                    return world.state({x, y, z});
                };
                const bool needsLight = rules.block(id).support == Support::Mushroom;
                return rules.CanPlaceAt(id, cell.x, cell.y, cell.z, side, state,
                                        needsLight ? world.light(cell) : 0);
            }

            bool fits(int id, Cell cell, int side) const {
                if (cell.y < world.bottomY || cell.y > world.topY) {
                    return false;
                }
                const auto& placed = rules.block(id);
                if (placed.box && Obstructed(world, cell, *placed.box)) {
                    return false;
                }
                if (id == block::Anvil && rules.block(BlockId(world.state(cell))).anvilReplaces) {
                    return true;
                }
                return materialReplaceable(cell) && canStay(id, cell, side);
            }

            bool sameSlab(uint16_t state) const {
                return BlockId(state) == held.id && (BlockMeta(state) & 7) == (held.damage & 7);
            }

            bool completesClickedSlab() const {
                constexpr int upperHalf = 8;
                const bool upper = (BlockMeta(clicked) & upperHalf) != 0;
                return sameSlab(clicked) && ((face == 1 && !upper) || (face == 0 && upper));
            }

            PlacementResult placeBlock() const;
            PlacementResult placePlant() const;
            PlacementResult placeSeeds() const;
            PlacementResult placeDoor() const;
            PlacementResult placeSkull() const;
            PlacementResult placeArmorStand() const;
            PlacementResult till() const;
            PlacementResult dye() const;
            PlacementResult run() const;

            // Signs and banners wait for the server to choose between the wall and the ground.
            bool attaches(int standing) const {
                return face != 0 && block.solid && mayEdit(beside, face) && canStay(standing, beside, face) &&
                       materialReplaceable(beside);
            }
        };

        PlacementResult Click::placeBlock() const {
            if (held.count <= 0) {
                return nothing;
            }
            if (const int doubled = rules.block(held.id).doubled) {
                if (!mayEdit(beside, face)) {
                    return nothing;
                }
                const bool here = completesClickedSlab();
                if (here || sameSlab(world.state(beside))) {
                    const Cell cell = here ? at : beside;
                    return Obstructed(world, cell, fullCube)
                               ? success
                               : use({{cell, BlockState(doubled, held.damage & 7)}}, true);
                }
            }
            const Cell cell = target();
            if (held.id == block::SnowLayer) {
                if (!mayEdit(at, face)) {
                    return nothing;
                }
                const bool here = face == 1 && BlockId(clicked) == block::SnowLayer;
                const Cell snow = here ? at : cell;
                const uint16_t layers = world.state(snow);
                constexpr int fullBlock = 7;
                if (BlockId(layers) == block::SnowLayer && BlockMeta(layers) < fullBlock) {
                    const int added = BlockMeta(layers) + 1;
                    if (!Obstructed(world, snow, {0, 0, 0, 1, added * 0.125, 1})) {
                        return use({{snow, BlockState(held.id, added)}}, true);
                    }
                }
            }
            if (!mayEdit(cell, face)) {
                return nothing;
            }
            if (rules.solidBlocksStopBelowTop && cell.y == world.topY && rules.block(held.id).solid) {
                return nothing;
            }
            if (!fits(held.id, cell, face)) {
                return nothing;
            }
            const auto state = rules.PlacedState(held.id, held.damage, face, click.hitY, click.yaw, clicked);
            return state ? use({{cell, *state}}, true) : success;
        }

        PlacementResult Click::placePlant() const {
            const bool thinSnow = BlockId(clicked) == block::SnowLayer && BlockMeta(clicked) == 0;
            const int side = thinSnow ? 1 : face;
            const Cell cell = target();
            const int id = rules.item(held.id).places;
            if (!mayEdit(cell, side) || held.count <= 0 || !fits(id, cell, side)) {
                return nothing;
            }
            const bool turns = id == block::UnpoweredRepeater || id == block::UnpoweredComparator;
            return use({{cell, BlockState(id, turns ? (HorizontalFacing(click.yaw) + 2) & 3 : 0)}});
        }

        PlacementResult Click::placeSeeds() const {
            const int crop = rules.item(held.id).places;
            const int soil =
                rules.block(crop).support == Support::SoulSand ? block::SoulSand : block::Farmland;
            const Cell above{at.x, at.y + 1, at.z};
            if (face != 1 || !mayEdit(beside, face) || BlockId(clicked) != soil || world.state(above) != 0) {
                return nothing;
            }
            return use({{above, BlockState(crop)}});
        }

        PlacementResult Click::placeDoor() const {
            if (face != 1) {
                return nothing;
            }
            const Cell lower = target();
            const Cell upper{lower.x, lower.y + 1, lower.z};
            if (!mayEdit(lower, face) || lower.y >= world.topY ||
                !rules.SolidTop(world.state({lower.x, lower.y - 1, lower.z})) ||
                !materialReplaceable(lower) || !materialReplaceable(upper)) {
                return nothing;
            }
            constexpr int upperHalf = 8;
            const int door = rules.item(held.id).places;
            const int facing = (HorizontalFacing(click.yaw) + 1) & 3;
            return use({{lower, BlockState(door, facing)}, {upper, BlockState(door, upperHalf)}});
        }

        PlacementResult Click::placeSkull() const {
            const Cell cell = target();
            if (face == 0 || (cell != at && !block.solid) || !mayEdit(cell, face) ||
                !materialReplaceable(cell)) {
                return nothing;
            }
            return use({});
        }

        PlacementResult Click::placeArmorStand() const {
            const Cell cell = target();
            if (face == 0 || !mayEdit(cell, face)) {
                return nothing;
            }
            for (const Cell part : {cell, Cell{cell.x, cell.y + 1, cell.z}}) {
                if (!rules.Replaceable(world.state(part))) {
                    return nothing;
                }
            }
            return Obstructed(world, cell, {0, 0, 0, 1, 2, 1}, true) ? nothing : use({});
        }

        PlacementResult Click::till() const {
            if (!mayEdit(beside, face) || face == 0 || world.state({at.x, at.y + 1, at.z}) != 0) {
                return nothing;
            }
            constexpr int coarse = 1;
            const auto becomes = [&](int id) {
                return PlacementResult{.succeeded = true, .changes = {{at, BlockState(id)}}};
            };
            if (BlockId(clicked) == block::Grass || clicked == BlockState(block::Dirt)) {
                return becomes(block::Farmland);
            }
            return clicked == BlockState(block::Dirt, coarse) ? becomes(block::Dirt) : nothing;
        }

        PlacementResult Click::dye() const {
            constexpr int cocoaBeans = 3, boneMeal = 15, jungle = 3;
            if (!mayEdit(beside, face)) {
                return nothing;
            }
            if (held.damage == boneMeal) {
                return rules.Grows(clicked) ? success : nothing;
            }
            if (held.damage != cocoaBeans || BlockId(clicked) != block::Log ||
                (BlockMeta(clicked) & 3) != jungle || face < 2) {
                return nothing;
            }
            static constexpr int towardsLog[6] = {0, 0, 0, 2, 3, 1};
            return world.state(beside) == 0 ? use({{beside, BlockState(block::Cocoa, towardsLog[face])}})
                                            : success;
        }

        PlacementResult Click::run() const {
            const auto when = [](bool condition) {
                return condition ? success : nothing;
            };
            const auto& item = rules.item(held.id);
            switch (item.onBlock) {
            case OnBlock::Nothing:
                return rules.ItemBlock(held.id) ? placeBlock() : nothing;
            case OnBlock::Succeeds:
                return success;
            case OnBlock::Plant:
                return placePlant();
            case OnBlock::Seeds:
                return placeSeeds();
            case OnBlock::Door:
                return placeDoor();
            case OnBlock::Banner:
            case OnBlock::Sign:
                return when(attaches(item.places));
            case OnBlock::Skull:
                return placeSkull();
            case OnBlock::Hoe:
                return till();
            case OnBlock::Dye:
                return dye();
            case OnBlock::FlintAndSteel: {
                PlacementResult lit = when(mayEdit(beside, face));
                if (lit.succeeded && world.state(beside) == 0) {
                    lit.changes = {{beside, BlockState(item.places)}};
                }
                return lit;
            }
            case OnBlock::Minecart:
                return block.rail ? use({}) : nothing;
            case OnBlock::ArmorStand:
                return placeArmorStand();
            case OnBlock::Hanging:
                return when(face >= 2 && mayEdit(beside, face));
            case OnBlock::Lead:
                return when(block.fence);
            case OnBlock::EnderEye: {
                constexpr int filled = 4;
                return when(mayEdit(beside, face) && BlockId(clicked) == block::EndPortalFrame &&
                            (BlockMeta(clicked) & filled) == 0);
            }
            case OnBlock::Record:
                return when(BlockId(clicked) == block::Jukebox && (BlockMeta(clicked) & 1) == 0);
            }
            std::unreachable();
        }
    }

    bool Obstructed(const PlacementWorld& world, Cell cell, const Box& box, bool byAnything) {
        const Box placed = box.Offset(cell.x, cell.y, cell.z);
        return overlaps(world.player, placed) ||
               std::ranges::any_of(world.actors, [&](const Obstacle& actor) {
                   return (byAnything || actor.stopsBlocks) && overlaps(actor.box, placed);
               });
    }

    bool CanPlaceItemBlock(const InteractionRules& rules, const PlacementWorld& world, const HeldStack& held,
                           const BlockClick& at) {
        const Click click{rules, world, held, at};
        if (rules.block(held.id).doubled != 0 &&
            (click.completesClickedSlab() || click.sameSlab(world.state(click.beside)))) {
            return true;
        }
        const int id = rules.ItemBlock(held.id);
        if (BlockId(click.clicked) == block::SnowLayer) {
            return click.fits(id, click.at, 1);
        }
        return click.fits(id, click.target(), click.face);
    }

    PlacementResult UseItemOnBlock(const InteractionRules& rules, const PlacementWorld& world,
                                   const HeldStack& held, const BlockClick& click) {
        return Click{rules, world, held, click}.run();
    }
}
