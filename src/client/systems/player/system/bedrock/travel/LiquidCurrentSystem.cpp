#include "client/systems/player/system/bedrock/travel/LiquidCurrentSystem.hpp"

#include "world/movement/FluidState.hpp"
#include "world/movement/PlayerCollision.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace perlin::movement {
    namespace bds = physics::bds;

    namespace {
        struct Side {
            int x, z;
            uint8_t face;
        };
        constexpr std::array<Side, 4> kSides{{{0, -1, 4}, {1, 0, 32}, {0, 1, 8}, {-1, 0, 16}}};

        struct LiquidCell {
            bds::BlockPosition at;
            uint8_t edges;
        };

        bds::BlockPosition beside(const bds::BlockPosition& at, const Side& side) {
            return {at[0] + side.x, at[1], at[2] + side.z};
        }

        physics::BlockShape blockAt(const physics::World& world, const bds::BlockPosition& at) {
            return world.Query(at[0], at[1], at[2]);
        }

        physics::LiquidWall wallAt(const physics::World& world, const bds::BlockPosition& at) {
            return world.CollisionQuery(at[0], at[1], at[2]).WallForLiquid();
        }

        // Falling liquid counts as full, and a cell without this liquid is -1.
        int levelOf(const physics::BlockShape& block, uint8_t liquid) {
            if (block.fluid != liquid) {
                return -1;
            }
            return block.fluidDepth < 8 ? block.fluidDepth : 0;
        }

        bds::Float3 normalized(bds::Float3 flow) {
            const float length = std::sqrt(flow.z * flow.z + (flow.y * flow.y + flow.x * flow.x));
            if (length < 0.0001f) {
                return {};
            }
            return {flow.x / length, flow.y / length, flow.z / length};
        }

        bool fallsAlongWall(const physics::World& world, const bds::BlockPosition& at) {
            return std::ranges::any_of(kSides, [&](const Side& side) {
                auto next = beside(at, side);
                if (wallAt(world, next).guidesFall) {
                    return true;
                }
                ++next[1];
                return wallAt(world, next).guidesFall;
            });
        }

        bds::Float3 flowAt(const physics::World& world, const bds::BlockPosition& at) {
            const auto here = blockAt(world, at);
            const int level = levelOf(here, here.fluid);
            bds::Float3 flow{};
            for (const Side& side : kSides) {
                auto next = beside(at, side);
                int drop = 0;
                if (const int other = levelOf(blockAt(world, next), here.fluid); other >= 0) {
                    drop = other - level;
                } else if (!wallAt(world, next).stopsFlow) {
                    --next[1];
                    const int below = levelOf(blockAt(world, next), here.fluid);
                    drop = below >= 0 ? below - level + 8 : 0;
                }
                flow.x += static_cast<float>(drop * side.x);
                flow.z += static_cast<float>(drop * side.z);
            }
            if (here.fluidDepth >= 8 && fallsAlongWall(world, at)) {
                flow = normalized(flow);
                flow.y -= 6.0f;
            }
            return normalized(flow);
        }

        bool flows(const physics::World& world, const std::vector<LiquidCell>& cells) {
            const auto running = [&](const bds::BlockPosition& at, uint8_t liquid) {
                const auto block = blockAt(world, at);
                return block.fluid == liquid && block.fluidDepth != 0;
            };
            return std::ranges::any_of(cells, [&](const LiquidCell& cell) {
                const uint8_t liquid = blockAt(world, cell.at).fluid;
                return running(cell.at, liquid) || std::ranges::any_of(kSides, [&](const Side& side) {
                           return (cell.edges & side.face) != 0 && running(beside(cell.at, side), liquid);
                       });
            });
        }

        std::vector<LiquidCell> touchedCells(const physics::World& world, const physics::Box& body,
                                             uint32_t material) {
            const auto bounds = bds::MakeLiquidQueryBounds(physics::collision::CollisionBox(body));
            std::vector<LiquidCell> cells;
            bds::CollectLiquidCells(
                material == physics::kLavaMaterial ? bounds.lava : bounds.water, material, true,
                [&](const bds::BlockPosition& at) {
                    return physics::FluidMaterial(blockAt(world, at));
                },
                [&](const bds::BlockPosition& at, uint8_t edges) {
                    cells.push_back({at, edges});
                });
            return cells;
        }
    }

    void pushByCurrent(Query<ReadWrite<physics::State>, Has<Travelling>, Without<WasFlying>> actors,
                       Shared<Terrain> terrain) {
        const auto& world = *terrain->blocks;
        for (const auto [actor, state] : actors.each()) {
            const bool low = state.collisionHeight == static_cast<float>(physics::kSneakHeight);
            const auto body = physics::BoundingBox(state, low);
            const uint32_t material = physics::FluidAround(world, body);
            if (material == 0) {
                continue;
            }
            const auto cells = touchedCells(world, body, material);
            if (!flows(world, cells)) {
                continue;
            }
            bds::Float3 flow{};
            for (const LiquidCell& cell : cells) {
                const auto part = flowAt(world, cell.at);
                flow = {flow.x + part.x, flow.y + part.y, flow.z + part.z};
            }
            flow = normalized(flow);
            const float strength = material == physics::kLavaMaterial ? 0.0035f : 0.014f;
            const auto velocity = physics::VelocityOf(state);
            physics::SetVelocity(state, {velocity.x + flow.x * strength, velocity.y + flow.y * strength,
                                         velocity.z + flow.z * strength});
        }
    }
}
