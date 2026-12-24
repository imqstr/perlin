#include "client/systems/player/system/bedrock/RiptideSystem.hpp"

namespace perlin::movement {
    void startRiptide(Query<Read<physics::State>, ReadWrite<physics::Input>, Read<NearbyMobs>,
                            Maybe<RiptideRequest, Simulated>>
                          actors,
                      Change<RiptideRequest> requests) {
        for (const auto [actor, state, input, mobs] : actors.each()) {
            const auto* request = actors.find<RiptideRequest>(actor);
            if (request && actors.has<Simulated>(actor) && !input.immobile) {
                input.riptideLevel = request->level;
            }
            if (input.riptideLevel > 0 || state.spinAttack) {
                input.mobBoxes = mobs.boxes;
            }
        }
        requests.clear();
    }
}
