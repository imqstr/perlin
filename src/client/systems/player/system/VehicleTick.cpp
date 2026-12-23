#include "client/systems/player/system/VehicleTick.hpp"

#include "client/systems/player/system/BoatDrivingSystem.hpp"
#include "client/systems/player/system/HorseDrivingSystem.hpp"
#include "client/systems/player/system/VehicleCorrectionSystem.hpp"

namespace perlin::movement {
    namespace {
        constexpr System driving[]{
            system<driveBoats>,
            system<driveHorses>,
        };

        constexpr System correcting[]{
            system<correctVehicles>,
        };
    }

    const std::span<const System> vehicleTick = driving;
    const std::span<const System> vehicleCorrection = correcting;
}
