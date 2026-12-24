#include "client/systems/actor/system/shared/FlightHistorySystem.hpp"

#include <algorithm>

namespace perlin::entity {
    void recordFlight(Query<Read<Transform>, ReadWrite<FlightHistory>, Without<Death>> dragons) {
        for (const auto [actor, transform, history] : dragons.each()) {
            const FlightFrame now{transform.yaw, static_cast<float>(transform.pos.y)};
            auto frames = std::make_shared<FlightFrames>();
            if (history.flightFrames) {
                std::ranges::copy(history.flightFrames->begin(), history.flightFrames->end() - 1,
                                  frames->begin() + 1);
                frames->front() = now;
            } else {
                frames->fill(now);
            }
            history.flightFrames = std::move(frames);
        }
    }
}
