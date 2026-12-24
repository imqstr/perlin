#include "client/systems/player/system/java/BlockContactSystem.hpp"

#include "world/movement/java/1.20.1/Physics.hpp"

#include <algorithm>
#include <cmath>
#include <glm/vec3.hpp>
#include <optional>

namespace perlin::movement {
    namespace {
        using physics::java189::Floor;

        template <class Visit>
        void forTouchedCells(const physics::State& state, const JavaTerrain& terrain, Visit visit) {
            const auto body = physics::java189::Body(state);
            for (int x = Floor(body.x0 + 0.001); x <= Floor(body.x1 - 0.001); ++x) {
                for (int z = Floor(body.z0 + 0.001); z <= Floor(body.z1 - 0.001); ++z) {
                    for (int y = Floor(body.y0 + 0.001); y <= Floor(body.y1 - 0.001); ++y) {
                        visit(glm::ivec3{x, y, z}, terrain.cells.Query(x, y, z));
                    }
                }
            }
        }

        void ride(physics::State& state, int8_t column, bool surface) {
            if (column < 0) {
                state.vy = std::max(surface ? -0.9 : -0.3, state.vy - 0.03);
            } else {
                state.vy = std::min(surface ? 1.8 : 0.7, state.vy + (surface ? 0.1 : 0.06));
            }
            if (!surface) {
                state.fallDistance = 0;
            }
        }

        void slideDownHoney(physics::State& state, const glm::ivec3& cell) {
            if (state.onGround || state.y > cell.y + 0.9375 - 1e-7 || state.vy >= -0.08) {
                return;
            }
            const double edge = 0.4375 + physics::java189::kHalfWidth;
            if (std::abs(cell.x + 0.5 - state.x) + 1e-7 <= edge &&
                std::abs(cell.z + 0.5 - state.z) + 1e-7 <= edge) {
                return;
            }
            if (state.vy < -0.13) {
                const double factor = -0.05 / state.vy;
                state.vx *= factor;
                state.vz *= factor;
            }
            state.vy = -0.05;
            state.fallDistance = 0;
        }

        std::optional<JavaStuckInBlock> stuckIn(const physics::BlockShape& block, bool holdsFeet) {
            if (block.web) {
                return JavaStuckInBlock{0.25f, 0.05f};
            }
            if (block.berryBush) {
                return JavaStuckInBlock{0.8f, 0.75f};
            }
            if (block.powderSnow && holdsFeet) {
                return JavaStuckInBlock{0.9f, 1.5f};
            }
            return std::nullopt;
        }
    }

    void touchJava189Blocks(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>, Maybe<Flying>> walkers,
                            Shared<JavaTerrain> terrain, Change<JavaStuckInBlock> stuck) {
        for (const auto [actor, state] : walkers.each()) {
            const bool flies = walkers.has<Flying>(actor);
            forTouchedCells(state, *terrain, [&](const glm::ivec3&, const physics::BlockShape& block) {
                if (block.web && !flies) {
                    stuck.put(actor, {0.25f, 0.05f});
                    state.fallDistance = 0;
                }
                if (block.speedFactor < 1) {
                    state.vx *= .4;
                    state.vz *= .4;
                }
            });
        }
    }

    void touchJava1201Blocks(JavaWalkers<ReadWrite<physics::State>, Without<Spectator>> walkers,
                             Shared<JavaTerrain> terrain, Change<JavaStuckInBlock> stuck) {
        for (const auto [actor, state] : walkers.each()) {
            const glm::ivec3 feet{Floor(state.x), Floor(state.y), Floor(state.z)};
            forTouchedCells(state, *terrain, [&](const glm::ivec3& cell, const physics::BlockShape& block) {
                if (block.bubbleColumn != 0) {
                    ride(state, block.bubbleColumn, terrain->cells.Query(cell.x, cell.y + 1, cell.z).isAir);
                }
                if (const auto hold = stuckIn(block, cell == feet)) {
                    stuck.put(actor, *hold);
                    state.fallDistance = 0;
                } else if (block.honey) {
                    slideDownHoney(state, cell);
                }
            });
        }
    }

    void
    slowOnJava1201Block(JavaWalkers<ReadWrite<physics::State>, Read<ArmorPerks>, Without<Spectator>> walkers,
                        Shared<JavaTerrain> terrain) {
        constexpr uint8_t soulSand = 4;
        for (const auto [actor, state, armor] : walkers.each()) {
            const auto speedOn = [&](const physics::BlockShape& block) {
                return block.surface == soulSand && armor.soulSpeed ? 1.0f : block.speedFactor;
            };
            const auto feet = terrain->blockAt(state.x, state.y, state.z);
            const float factor = speedOn(feet) != 1 || feet.fluid == 1
                                     ? speedOn(feet)
                                     : speedOn(physics::java1201::Support(state, terrain->cells));
            state.vx *= factor;
            state.vz *= factor;
        }
    }
}
