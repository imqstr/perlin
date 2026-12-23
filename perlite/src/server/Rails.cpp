#include "server/Rails.hpp"

#include "server/Server.hpp"
#include "world/level/chunk/ChunkManager.hpp"

#include <bit>

namespace perlin::server {
    namespace {
        using bedrock::Blocks;
        using bedrock::IVec3;

        constexpr int kNorth = 0, kEast = 1, kSouth = 2, kWest = 3;
        constexpr unsigned kNorthSouth = (1u << kNorth) | (1u << kSouth);
        constexpr unsigned kEastWest = (1u << kEast) | (1u << kWest);
        constexpr IVec3 kOffsets[] = {{0, 0, -1}, {1, 0, 0}, {0, 0, 1}, {-1, 0, 0}};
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
            IVec3 pos;
            uint16_t block;
            const Shape* shape;
        };

        std::optional<Track> TrackAt(const ChunkManager& world, IVec3 pos) {
            const auto block = world.GetBlock(pos.x, pos.y, pos.z);
            if (const Shape* shape = ShapeOf(block))
                return Track{pos, block, shape};
            return std::nullopt;
        }

        std::optional<Track> AdjacentTrack(const ChunkManager& world, IVec3 pos, int side) {
            for (int dy : {0, 1, -1})
                if (auto track = TrackAt(world, (pos + kOffsets[side]).Up(dy)))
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

        bool HasTopSupport(const ChunkManager& world, IVec3 pos) {
            return Blocks::Get().Entry(world.GetBlock(pos.x, pos.y, pos.z)).topCentre;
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

        Contacts ExistingContacts(const ChunkManager& world, const Track& track) {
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

    namespace rail {
        std::optional<IVec3> SlopeSupport(uint16_t block) {
            const Shape* shape = ShapeOf(block);
            if (shape && shape->rise >= 0)
                return kOffsets[shape->rise];
            return std::nullopt;
        }
    }

    uint16_t Server::RailPlacementState(int dimension, int x, int y, int z, uint16_t block) {
        if (!ShapeOf(block))
            return block;
        const ChunkManager& world = World(dimension);
        const IVec3 pos{x, y, z};
        Contacts contacts;
        for (int side : {kNorth, kEast, kSouth, kWest}) {
            const auto other = AdjacentTrack(world, pos, side);
            if (!other || !HasTopSupport(world, other->pos.Down()))
                continue;
            const int opposite = OppositeSide(side);
            if (CanJoin(ExistingContacts(world, *other), opposite))
                contacts.Add(side, other->pos.y > y);
        }
        const int shape = SelectShape(contacts, CanCurve(block), 0);
        return Blocks::Get().With(block, kShapeState, static_cast<int32_t>(shape));
    }

    void Server::RefreshRails(int dimension, int x, int y, int z, uint16_t old, uint16_t block, bool placed) {
        if (old == block)
            return;
        const Shape* after = ShapeOf(block);
        const Shape* shape = after ? (placed ? after : nullptr) : ShapeOf(old);
        if (!shape)
            return;

        ChunkManager& world = World(dimension);
        const Track changed{{x, y, z}, block, shape};
        for (int side : {kNorth, kEast, kSouth, kWest}) {
            if (!changed.shape->Reaches(side))
                continue;
            const auto other = AdjacentTrack(world, changed.pos, side);
            if (!other || !HasTopSupport(world, other->pos.Down()))
                continue;

            const int opposite = OppositeSide(side);
            Contacts contacts = ExistingContacts(world, *other);
            if (after) {
                if (Meet(changed, *other, side))
                    continue;
                if (!CanJoin(contacts, opposite))
                    continue;
                contacts.Add(opposite, y > other->pos.y);
            } else {
                if (!Meet(changed, *other, side))
                    continue;
                if (auto support = rail::SlopeSupport(other->block);
                    support && !HasTopSupport(world, other->pos + *support))
                    continue;
            }

            const int nextShape =
                SelectShape(contacts, CanCurve(other->block), side == kEast || side == kWest ? 1 : 0);
            if (after && !Meet(changed, {other->pos, other->block, &kShapes[nextShape]}, side))
                continue;
            const uint16_t next =
                Blocks::Get().With(other->block, kShapeState, static_cast<int32_t>(nextShape));
            const auto [nx, ny, nz] = other->pos;
            if (other->block != next && world.SetBlock(nx, ny, nz, next))
                QueueBlockUpdate(dimension, nx, ny, nz, next, 0);
        }
    }
}
