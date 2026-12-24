#include "client/systems/player/system/bedrock/decision/ForwardPushSystem.hpp"
#include "client/systems/player/system/bedrock/decision/SprintAxis.hpp"

namespace perlin::movement {
    void pushForward(Query<Read<physics::MoveVector>, ReadWrite<ForwardPush>> actors) {
        for (const auto [actor, move, push] : actors.each()) {
            push.update(move.forward >= kSprintAxis);
        }
    }
}
