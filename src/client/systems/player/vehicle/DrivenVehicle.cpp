#include "client/systems/player/vehicle/DrivenVehicle.hpp"

#include "client/systems/player/component/Terrain.hpp"
#include "client/systems/player/vehicle/VehiclePose.hpp"
#include "client/systems/player/vehicle/VehicleTick.hpp"

#include <ranges>

namespace perlin::movement::vehicle {
    namespace {
        template <class Tick> void record(entt::registry& vehicles) {
            for (const auto [vehicle, history] : vehicles.view<TickHistory<Tick>>().each()) {
                history.record({.given = {vehicles, vehicle}, .after = {vehicles, vehicle}});
            }
        }

        template <class Tick> void stampLast(entt::registry& vehicles, uint64_t tick) {
            for (const auto [vehicle, history] : vehicles.view<TickHistory<Tick>>().each()) {
                history.ticks.back().tick = tick;
            }
        }

        template <class Tick>
        bool replay(entt::registry& vehicles, const session::VehicleCorrection& server) {
            bool moved = false;
            for (const auto [vehicle, history] : vehicles.view<TickHistory<Tick>>().each()) {
                Tick* predicted = history.rewind(server.tick);
                if (!predicted) {
                    continue;
                }
                predicted->after.restore(vehicles, vehicle);
                if (poseOf(vehicles, vehicle).agreesWith(server)) {
                    history.ticks.back().after.restore(vehicles, vehicle);
                    continue;
                }
                place(vehicles, vehicle, server);
                predicted->after = {vehicles, vehicle};
                for (Tick& later : history.ticks | std::views::drop(1)) {
                    later.given.restore(vehicles, vehicle);
                    ecs::run(vehicleTick, vehicles);
                    later.after = {vehicles, vehicle};
                }
                moved = true;
            }
            return moved;
        }
    }

    void drive(entt::registry& vehicles, const physics::World& world) {
        vehicles.ctx().insert_or_assign(Terrain{&world});
        ecs::run(vehicleTick, vehicles);
        record<BoatTick>(vehicles);
        record<HorseTick>(vehicles);
    }

    void stamp(entt::registry& vehicles, uint64_t tick) {
        stampLast<BoatTick>(vehicles, tick);
        stampLast<HorseTick>(vehicles, tick);
    }

    bool correct(entt::registry& vehicles, const session::VehicleCorrection& server,
                 const physics::World& world) {
        vehicles.ctx().insert_or_assign(Terrain{&world});
        const bool boat = replay<BoatTick>(vehicles, server);
        const bool horse = replay<HorseTick>(vehicles, server);
        return boat || horse;
    }
}
