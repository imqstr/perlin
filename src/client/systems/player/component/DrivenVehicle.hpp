#pragma once
#include "client/systems/player/component/TickHistory.hpp"

#include <cstdint>

namespace perlin::movement {
    template <class Vehicle, class Steering> struct DrivenVehicle {
        struct Tick {
            uint64_t tick = 0;
            Steering steering;
            Vehicle after;
        };

        int64_t uniqueId = 0;
        uint64_t runtimeId = 0;
        Vehicle vehicle;
        Steering steering;
        TickHistory<Tick> history;
    };
}
