#include "client/systems/player/system/VehicleCorrectionSystem.hpp"

#include "client/systems/player/VehiclePose.hpp"

#include <ranges>

namespace perlin::movement {
    namespace {
        template <class Vehicle, class Steering, class Step>
        bool correct(DrivenVehicle<Vehicle, Steering>& driven, const session::VehicleCorrection& server,
                     Step step) {
            auto* predicted = driven.history.rewind(server.tick);
            if (!predicted || poseOf(predicted->after).agreesWith(server)) {
                return false;
            }
            place(predicted->after, server);
            driven.vehicle = predicted->after;
            for (auto& later : driven.history.ticks | std::views::drop(1)) {
                step(driven.vehicle, later.steering);
                later.after = driven.vehicle;
            }
            return true;
        }
    }

    void correctVehicles(Query<ReadWrite<RidingBoat>> boats, Query<ReadWrite<RidingHorse>> horses,
                         Shared<session::VehicleCorrection> server, Shared<Terrain> terrain,
                         Change<VehicleMoved> moved) {
        for (const auto [actor, boat] : boats.each()) {
            if (correct(boat, *server, [&](auto& vehicle, const auto& steering) {
                    physics::vehicle::TickBoat(vehicle, steering, {}, *terrain->blocks);
                })) {
                moved.put(actor);
            }
        }
        for (const auto [actor, horse] : horses.each()) {
            if (correct(horse, *server, [&](auto& vehicle, const auto& steering) {
                    physics::vehicle::TickHorse(vehicle, steering, *terrain->blocks);
                })) {
                moved.put(actor);
            }
        }
    }
}
