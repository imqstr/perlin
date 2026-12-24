#pragma once
#include "world/actor/access/Roster.hpp"
#include "world/actor/component/Position.hpp"

#include <cmath>
#include <cstdint>
#include <entt/entity/registry.hpp>
#include <unordered_map>
#include <vector>

namespace perlin::server::actor {
    // The living actors by 8x8 block column, as they stood when the tick began.
    class Grid {
    public:
        void rebuild(const entt::registry& world, const std::vector<entt::entity>& actors);

        // Visits the cells within radius; the caller checks the distance to where an actor is by now.
        template <class Visit>
        void within(const entt::registry& world, double x, double z, double radius, Visit&& visit) const {
            cells(world, column(x - radius - 2.0), column(x + radius + 2.0), column(z - radius - 2.0),
                  column(z + radius + 2.0), visit);
        }
        // Visits the cell of a position and the eight around it.
        template <class Visit>
        void around(const entt::registry& world, const Position& at, Visit&& visit) const {
            const int x = column(at.x), z = column(at.z);
            cells(world, x - 1, x + 1, z - 1, z + 1, visit);
        }

    private:
        static int column(double coordinate) {
            return static_cast<int>(std::floor(coordinate)) >> 3;
        }
        static uint64_t key(int x, int z) {
            return (static_cast<uint64_t>(static_cast<uint32_t>(x)) << 32) | static_cast<uint32_t>(z);
        }
        template <class Visit>
        void cells(const entt::registry& world, int x0, int x1, int z0, int z1, Visit&& visit) const {
            for (int x = x0; x <= x1; ++x) {
                for (int z = z0; z <= z1; ++z) {
                    const auto cell = lists.find(key(x, z));
                    if (cell == lists.end()) {
                        continue;
                    }
                    for (const auto actor : cell->second) {
                        if (world.valid(actor)) {
                            visit(actor);
                        }
                    }
                }
            }
        }

        std::unordered_map<uint64_t, std::vector<entt::entity>> lists;
    };

    // The grid for a system: visits actors without handing out the registry.
    class Neighbours {
    public:
        explicit Neighbours(entt::registry& world) : world(&world), grid(&world.ctx().get<Grid>()) {}

        template <class Visit> void within(double x, double z, double radius, Visit&& visit) const {
            grid->within(*world, x, z, radius, visit);
        }
        template <class Visit> void around(const Position& at, Visit&& visit) const {
            grid->around(*world, at, visit);
        }

    private:
        const entt::registry* world;
        const Grid* grid;
    };

    class Everyone {
    public:
        explicit Everyone(entt::registry& world) : world(&world), roster(&world.ctx().get<Roster>()) {}

        template <class Visit> void each(Visit&& visit) const {
            eachOf(*world, roster->actors, visit);
        }
        void index(Grid& grid) const {
            grid.rebuild(*world, roster->actors);
        }

    private:
        const entt::registry* world;
        const Roster* roster;
    };
}
