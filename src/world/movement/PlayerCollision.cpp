#include "world/movement/PlayerCollision.hpp"

#include "world/movement/CollisionCache.hpp"
#include "world/movement/BlockGeometry.hpp"
#include "world/movement/InsideQuery.hpp"
#include "world/movement/MoveFinalization.hpp"
#include "world/movement/PowderSnow.hpp"
#include "world/movement/Scaffolding.hpp"
#include "world/movement/WorldCollision.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>

namespace perlin::physics {
    bds::ScaffoldingCell World::ClimberCell(int x, int y, int z) const {
        using Cell = bds::ScaffoldingCell;
        const auto shape = Query(x, y, z);
        if (shape.scaffoldingStability >= 0)
            return Cell::Scaffold;
        if (shape.powderSnow)
            return Cell::PowderSnow;
        if (shape.fluid == 1)
            return Cell::Water;
        return shape.isAir && shape.Empty() ? Cell::Air : Cell::Other;
    }
    namespace collision {
        namespace {
            struct ShapeMetadata {
                uint8_t surface;
                bool preserveHorizontalMotion;
            };

            void Gather(const World& world, const Box& region, std::vector<Box>& out,
                        std::vector<ShapeMetadata>* metadata = nullptr, const Box* actorBox = nullptr,
                        bool fallThrough = false, float fallDistance = 0, bool canStandOnSnow = false) {
                out.clear();
                if (metadata)
                    metadata->clear();
                const auto nativeRegion = CollisionBox(region);
                bds::CollectUnavailableChunkBarriers(
                    nativeRegion,
                    [&](int32_t x, int32_t z) {
                        return bds::ChunkCollisionState{world.CollisionChunkReady(x, z)};
                    },
                    [&](const bds::CollisionBox& box) {
                        out.push_back({box[0], box[1], box[2], box[3], box[4], box[5]});
                        if (metadata)
                            metadata->push_back({0, true});
                    });
                bds::CollectTerrainCells(
                    nativeRegion, world.CollisionHeightLimits(),
                    [&](int32_t x, int32_t z) {
                        return world.CollisionColumnPresent(x, z);
                    },
                    [&](int32_t x, int32_t y, int32_t z) {
                        BlockShape shape = world.CollisionQuery(x, y, z);
                        const bds::BlockPosition position{x, y, z};
                        if (shape.scaffoldingStability >= 0 && actorBox &&
                            bds::ScaffoldingSupports(CollisionBox(*actorBox), position,
                                                     shape.scaffoldingStability, fallThrough)) {
                            shape.boxes.push_back({0, 0, 0, 1, 1, 1});
                        }
                        if (shape.powderSnow && actorBox) {
                            const float height = bds::PowderSnowSupportHeight(
                                static_cast<float>(actorBox->y0), static_cast<float>(y) + 1.0f, fallThrough,
                                fallDistance, canStandOnSnow);
                            if (height > 0)
                                shape.boxes.push_back({0, 0, 0, 1, height, 1});
                        }
                        const auto offset = shape.randomOffset
                                                ? bds::GenerateBlockOffset(*shape.randomOffset, position)
                                                : bds::Float3{};
                        const auto origin = bds::BlockCollisionOrigin(offset, position);
                        for (const auto& local : shape.boxes) {
                            const auto box = bds::TranslateBlockCollisionShape(CollisionBox(local), origin);
                            if (bds::AcceptBlockCollisionShape(box, &nativeRegion)) {
                                out.push_back({box[0], box[1], box[2], box[3], box[4], box[5]});
                                if (metadata)
                                    metadata->push_back({shape.surface, false});
                            }
                        }
                    },
                    [&](const bds::CollisionBox& box) {
                        out.push_back({box[0], box[1], box[2], box[3], box[4], box[5]});
                        if (metadata)
                            metadata->push_back({0, false});
                    });
            }

            template <class Emit>
            void CollectEntityBoxes(const World& world, const bds::CollisionBox& region, Emit&& emit) {
                const auto* entities = world.CollisionEntityBoxes();
                if (!entities)
                    return;
                bds::CollisionBox grown;
                for (int axis = 0; axis < 3; ++axis) {
                    const float low = bds::detail::Round(region[axis] + -0.25f);
                    const float high = bds::detail::Round(region[axis + 3] + 0.25f);
                    grown[axis] = low < high ? low : high;
                    grown[axis + 3] = low > high ? low : high;
                }
                for (const Box& entity : *entities) {
                    const auto box = CollisionBox(entity);
                    if (box[0] < grown[3] && grown[0] < box[3] && box[1] < grown[4] && grown[1] < box[4] &&
                        box[2] < grown[5] && grown[2] < box[5])
                        emit(box);
                }
            }

        }
        bool NoCollision(const World& world, const Box& box, std::vector<Box>& scratch) {
            Gather(world, box, scratch);
            CollectEntityBoxes(world, CollisionBox(box), [&](const bds::CollisionBox& b) {
                scratch.push_back(PhysicsBox(b));
            });
            for (const Box& b : scratch)
                if (b.Intersects(box))
                    return false;
            return true;
        }

        bds::CollisionBox CollisionBox(const Box& box) {
            return {static_cast<float>(box.x0), static_cast<float>(box.y0), static_cast<float>(box.z0),
                    static_cast<float>(box.x1), static_cast<float>(box.y1), static_cast<float>(box.z1)};
        }

        Box PhysicsBox(const bds::CollisionBox& box) {
            return {box[0], box[1], box[2], box[3], box[4], box[5]};
        }

        Obstacles FindObstacles(const World& world, const Box& start, bds::Float3 movement, float stepHeight,
                                Stance stance, const Obstacles* known) {
            const auto search =
                bds::SearchMovement(CollisionBox(start), {movement.x, movement.y, movement.z}, stepHeight);
            Obstacles out;
            std::vector regions{search.region};
            if (known) {
                out = *known;
                regions = bds::UncoveredRegions(search.region, known->region);
            }
            out.movement = search.movement;
            if (regions.empty())
                return out;
            out.region = search.region;
            out.preserveHorizontalMotion = false;
            std::vector<Box> found;
            std::vector<ShapeMetadata> metadata;
            for (const auto& region : regions) {
                found.clear();
                metadata.clear();
                Gather(world, PhysicsBox(region), found, &metadata, &start, stance.fallThrough,
                       stance.fallDistance, stance.canStandOnSnow);
                for (size_t i = 0; i < found.size(); ++i) {
                    out.boxes.push_back(CollisionBox(found[i]));
                    out.surfaces.push_back(metadata[i].surface);
                    out.preserveHorizontalMotion |= metadata[i].preserveHorizontalMotion;
                }
                CollectEntityBoxes(world, region, [&](const bds::CollisionBox& box) {
                    out.boxes.push_back(box);
                    out.surfaces.push_back(0);
                });
            }
            return out;
        }

        bds::CollisionMove Sweep(const bds::CollisionBox& start, const bds::CollisionVector& movement,
                                 const std::vector<bds::CollisionBox>& boxes,
                                 bds::CollisionVector recoveryLimits) {
            const std::array<bds::CollisionVector, 3> moves{
                {{0, movement[1], 0}, {movement[0], 0, 0}, {0, 0, movement[2]}}};
            return bds::ResolveMoves(start, moves, boxes, recoveryLimits);
        }
    }
    using namespace collision;
    Box Box::Expand(double dx, double dy, double dz) const {
        Box b = *this;
        (dx < 0 ? b.x0 : b.x1) += dx;
        (dy < 0 ? b.y0 : b.y1) += dy;
        (dz < 0 ? b.z0 : b.z1) += dz;
        return b;
    }

    bool Box::Intersects(const Box& o) const {
        return static_cast<float>(x1) > static_cast<float>(o.x0) &&
               static_cast<float>(x0) < static_cast<float>(o.x1) &&
               static_cast<float>(y1) > static_cast<float>(o.y0) &&
               static_cast<float>(y0) < static_cast<float>(o.y1) &&
               static_cast<float>(z1) > static_cast<float>(o.z0) &&
               static_cast<float>(z0) < static_cast<float>(o.z1);
    }

    bool World::InsideRegionReady(const bds::CollisionBox& bounds) const {
        return bds::InsideRegionReady(bounds, false, [&](int32_t x, int32_t z) {
            return bds::ChunkCollisionState{CollisionChunkReady(x, z)};
        });
    }

    bool PoseFits(const State& s, const World& world, double height) {
        thread_local std::vector<Box> scratch;
        auto bounds = CollisionBox(BoundingBox(s, false));
        bounds[4] = bounds[1] + static_cast<float>(height);
        for (int axis = 0; axis < 3; ++axis) {
            bounds[axis] += 0.01f;
            bounds[axis + 3] -= 0.01f;
            if (bounds[axis] > bounds[axis + 3])
                bounds[axis] = bounds[axis + 3] = (bounds[axis] + bounds[axis + 3]) * 0.5f;
        }
        const Box box{bounds[0], bounds[1], bounds[2], bounds[3], bounds[4], bounds[5]};
        return NoCollision(world, box, scratch);
    }

    BoxMove MoveBox(const World& world, const Box& start, float dx, float dy, float dz, bool wasOnGround,
                    bds::RecoveryState& recovery) {
        const auto obstacles = FindObstacles(world, start, {dx, dy, dz}, 0.0f);
        const auto& requested = obstacles.movement;
        const auto moved =
            Sweep(CollisionBox(start), requested, obstacles.boxes, bds::RecoveryLimits(recovery));
        bds::UpdateRecovery(recovery, moved.penetration >= 1.0e-6f, false);
        bds::MovementFlags flags;
        flags.onGround = wasOnGround;
        const auto result =
            bds::FinalizeMove(moved.box, 0.0f, {requested[0], requested[1], requested[2]},
                              {moved.displacement[0], moved.displacement[1], moved.displacement[2]},
                              {dx, dy, dz}, flags, false, obstacles.preserveHorizontalMotion);
        BoxMove out;
        out.x = result.position.x;
        out.y = result.position.y;
        out.z = result.position.z;
        out.vx = result.velocity.x;
        out.vy = result.velocity.y;
        out.vz = result.velocity.z;

        if (result.flags.verticalCollision)
            out.vy = 0.0f;
        out.onGround = result.flags.onGround;
        out.horizontalCollision = result.flags.horizontalCollision;
        out.verticalCollision = result.flags.verticalCollision;
        return out;
    }
}
