#include "client/systems/player/system/shared/FlightTapSystem.hpp"

namespace perlin::movement {
    void ageFlightTaps(Query<ReadWrite<FlightTap>> tapping, Change<FlightTap> taps) {
        for (const auto [actor, tap] : tapping.each()) {
            if (--tap.ticks == 0) {
                taps.remove(actor);
            }
        }
    }
}
