#include "server/blocks/Rails.hpp"

#include "world/level/block/Blocks.hpp"
#include "world/level/levelgen/bedrock/BlockTraits.hpp"

#include <bit>

namespace perlin::server {
    namespace {
        using bedrock::Blocks;

        constexpr int kNorth = 0, kEast = 1, kSouth = 2, kWest = 3;
        constexpr unsigned kNorthSouth = (1u << kNorth) | (1u << kSouth);
        constexpr unsigned kEastWest = (1u << kEast) | (1u << kWest);
        constexpr std::array<std::array<int, 3>, 4> kOffsets{{{0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}}};
        constexpr std::string_view kShapeState = "rail_direction";

        struct Shape {
            unsigned sides;
            int rise = -1;

            bool Reaches(int side) const {
                return (sides & (1u << side)) != 0;
            }
            int Height(int side) const {
                return rise == side ? 1 : 0;
            }
        };

        constexpr Shape kShapes[] = {
            {kNorthSouth},
            {kEastWest},
            {kEastWest, kEast},
            {kEastWest, kWest},
            {kNorthSouth, kNorth},
            {kNorthSouth, kSouth},
            {(1u << kSouth) | (1u << kEast)},
            {(1u << kSouth) | (1u << kWest)},
            {(1u << kNorth) | (1u << kWest)},
            {(1u << kNorth) | (1u << kEast)},
        };
        constexpr int kAscending[] = {4, 2, 5, 3};

        bool CanCurve(uint16_t block) {
            return Blocks::Get().NameIs(block, "minecraft:rail");
        }

        const Shape* ShapeOf(uint16_t block) {
            if (block == BlockRegistry::kAir || block >= bedrock::kFloodedBit)
                return nullptr;
            const auto shape = Blocks::Get().Int(block, kShapeState);
            if (!shape || *shape < 0 || *shape >= static_cast<int>(std::size(kShapes)))
                return nullptr;
            const auto& name = Blocks::Get().NameOf(block);
            if (name == "minecraft:rail" || name == "minecraft:golden_rail" ||
                name == "minecraft:activator_rail" || name == "minecraft:detector_rail")
                return &kShapes[*shape];
            return nullptr;
        }

        struct Track {
            BlockPos pos;
            uint16_t block;
            const Shape* shape;
        };

        std::optional<Track> TrackAt(const BlockWorld& world, BlockPos pos) {
            const uint16_t block = world.Read(pos).value_or(BlockRegistry::kAir);
            if (const Shape* shape = ShapeOf(block))
                return Track{pos, block, shape};
            return std::nullopt;
        }

        std::optional<Track> AdjacentTrack(const BlockWorld& world, BlockPos pos, int side) {
            for (int dy : {0, 1, -1})
                if (auto track = TrackAt(world, pos.Offset(kOffsets[side]).Up(dy)))
                    return track;
            return std::nullopt;
        }

        int OppositeSide(int side) {
            return (side + 2) % 4;
        }

        bool Meet(const Track& track, const Track& neighbour, int side) {
            const int opposite = OppositeSide(side);
            return track.shape->Reaches(side) && neighbour.shape->Reaches(opposite) &&
                   track.pos.y + track.shape->Height(side) ==
                       neighbour.pos.y + neighbour.shape->Height(opposite);
        }

        bool HasTopSupport(const BlockWorld& world, BlockPos pos) {
            return Blocks::Get().Entry(world.Read(pos).value_or(BlockRegistry::kAir)).topCentre;
        }

        struct Contacts {
            unsigned sides = 0;
            unsigned higher = 0;

            void Add(int side, bool uphill) {
                sides |= 1u << side;
                if (uphill)
                    higher |= 1u << side;
            }
        };

        Contacts ExistingContacts(const BlockWorld& world, const Track& track) {
            Contacts contacts;
            for (int side : {kNorth, kEast, kSouth, kWest}) {
                if (!track.shape->Reaches(side))
                    continue;
                if (auto other = AdjacentTrack(world, track.pos, side); other && Meet(track, *other, side))
                    contacts.Add(side, other->pos.y > track.pos.y);
            }
            return contacts;
        }

        bool CanJoin(const Contacts& existing, int side) {
            return std::popcount(existing.sides | (1u << side)) <= 2;
        }

        int SelectShape(const Contacts& contacts, bool curved, int fallback) {
            if (contacts.sides == 0)
                return fallback;
            if (curved)
                for (int corner : {6, 7, 9, 8})
                    if ((contacts.sides & kShapes[corner].sides) == kShapes[corner].sides)
                        return corner;

            const auto axis = (contacts.sides & kEastWest) != 0 ? kEastWest : kNorthSouth;
            for (int side : {kWest, kEast, kSouth, kNorth})
                if ((contacts.higher & axis & (1u << side)) != 0)
                    return kAscending[side];
            return axis == kEastWest ? 1 : 0;
        }
    }

    std::optional<std::array<int, 3>> Rails::SlopeSupport(uint16_t block) {
        const Shape* shape = ShapeOf(block);
        if (shape && shape->rise >= 0)
            return kOffsets[shape->rise];
        return std::nullopt;
    }

    uint16_t Rails::ShapeFor(const BlockPos& at, uint16_t block) const {
        if (!ShapeOf(block))
            return block;
        Contacts contacts;
        for (int side : {kNorth, kEast, kSouth, kWest}) {
            const auto other = AdjacentTrack(blocks, at, side);
            if (other && HasTopSupport(blocks, other->pos.Down()) &&
                CanJoin(ExistingContacts(blocks, *other), OppositeSide(side)))
                contacts.Add(side, other->pos.y > at.y);
        }
        const int shape = SelectShape(contacts, CanCurve(block), 0);
        return Blocks::Get().With(block, kShapeState, static_cast<int32_t>(shape));
    }

    void Rails::OnBlockChanged(const BlockChange& change) {
        if (change.before == change.after)
            return;
        const Shape* after = ShapeOf(change.after);
        const Shape* shape = after ? (change.placed ? after : nullptr) : ShapeOf(change.before);
        if (!shape)
            return;
        const Track changed{change.at, change.after, shape};
        for (int side : {kNorth, kEast, kSouth, kWest}) {
            if (!changed.shape->Reaches(side))
                continue;
            const auto other = AdjacentTrack(blocks, changed.pos, side);
            if (!other || !HasTopSupport(blocks, other->pos.Down()))
                continue;
            const int opposite = OppositeSide(side);
            Contacts contacts = ExistingContacts(blocks, *other);
            const bool meets = Meet(changed, *other, side);
            if (after) {
                if (meets || !CanJoin(contacts, opposite))
                    continue;
                contacts.Add(opposite, change.at.y > other->pos.y);
            } else {
                const auto support = SlopeSupport(other->block);
                if (!meets || (support && !HasTopSupport(blocks, other->pos.Offset(*support))))
                    continue;
            }
            const int nextShape =
                SelectShape(contacts, CanCurve(other->block), side == kEast || side == kWest ? 1 : 0);
            if (after && !Meet(changed, {other->pos, other->block, &kShapes[nextShape]}, side))
                continue;
            const uint16_t next =
                Blocks::Get().With(other->block, kShapeState, static_cast<int32_t>(nextShape));
            if (other->block != next)
                blocks.Write(other->pos, next, BlockWrite::Clients);
        }
    }
}
