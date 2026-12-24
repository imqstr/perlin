#include "client/systems/player/system/bedrock/decision/LowPoseSprintSystem.hpp"

namespace perlin::movement {
    void refuseLowSprint(Query<Read<SprintInput>, Maybe<Crawling, Sprinting, SwimBlocked>> actors,
                         Change<SprintRequest> requests) {
        for (const auto [actor, key] : actors.each()) {
            if (!actors.hasAny<Crawling, SwimBlocked>(actor)) {
                continue;
            }
            if (actors.has<Sprinting>(actor)) {
                requests.put(actor, SprintRequest::Stop);
            } else {
                requests.remove(actor);
            }
        }
    }
}
